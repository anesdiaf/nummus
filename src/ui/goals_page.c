#include "ui/goals_page.h"

#include "core/date.h"
#include "core/money.h"
#include "repositories/goal_repository.h"
#include "services/goal_service.h"
#include "services/settings_service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE_ERR_CAP 256
#define MONEY_TEXT_MAX 40

struct goals_page {
    database *db;

    financial_goal *goals;
    int goal_count;
    int64_t *saved;
    bool *saved_ok;

    bool dirty;
    char notice[PAGE_ERR_CAP];
    char status[PAGE_ERR_CAP];

    int status_filter; /* 0 all, 1 active, 2 completed, 3 paused, 4 archived */
    int sort_mode;     /* 0 status, 1 target date, 2 progress */
    int selected_idx;

    /* Goal form */
    bool form_open;
    bool form_editing;
    bool form_tried;
    int64_t form_id;
    char form_name[GOAL_NAME_MAX];
    char form_desc[GOAL_DESCRIPTION_MAX];
    char form_target[MONEY_TEXT_MAX];
    int form_currency_idx;
    bool form_has_date;
    cui_date form_date;
    int form_status_idx;

    /* Entry form */
    bool entry_open;
    bool entry_editing;
    bool entry_tried;
    int64_t entry_id;
    int64_t entry_goal_id;
    int entry_kind_idx; /* 0 contribution, 1 withdrawal */
    char entry_amount[MONEY_TEXT_MAX];
    cui_date entry_date;
    char entry_note[GOAL_NOTE_MAX];
    char entry_error[PAGE_ERR_CAP];

    /* Delete/confirm */
    bool delete_goal_open;
    int64_t delete_goal_id;
    char delete_goal_name[GOAL_NAME_MAX];

    bool delete_entry_open;
    int64_t delete_entry_id;
};

static const char *status_items[] = { "Active", "Completed", "Paused", "Archived" };
static const char *filter_items[] = { "All", "Active", "Completed", "Paused", "Archived" };
static const char *sort_items[] = { "Status", "Target date", "Progress" };
static const char *currency_items[] = { "DZD", "USD", "EUR" };
static const char *entry_kind_items[] = { "Contribution", "Withdrawal" };

static void iso_today(char *out, size_t cap) {
    cui_date d = cui_date_today();
    snprintf(out, cap, "%04d-%02d-%02d", d.year, d.month, d.day);
}

static cui_date iso_to_date(const char *iso) {
    cui_date d = { 0, 0, 0 };
    if (!iso || !iso[0]) return d;
    int y = 0, m = 0, day = 0;
    if (strlen(iso) == 10 && iso[4] == '-' && iso[7] == '-') {
        int ok = 1;
        for (int i = 0; i < 10; i++) {
            if (i == 4 || i == 7) continue;
            if (iso[i] < '0' || iso[i] > '9') { ok = 0; break; }
        }
        if (ok) {
            y = (iso[0]-'0')*1000 + (iso[1]-'0')*100 + (iso[2]-'0')*10 + (iso[3]-'0');
            m = (iso[5]-'0')*10 + (iso[6]-'0');
            day = (iso[8]-'0')*10 + (iso[9]-'0');
            d.year = y; d.month = m; d.day = day;
        }
    }
    return d;
}

static void date_to_iso(cui_date d, char *out, size_t cap) {
    if (d.year <= 0) { out[0] = '\0'; return; }
    snprintf(out, cap, "%04d-%02d-%02d", d.year, d.month, d.day);
}

static const char *status_name(goal_status s) {
    switch (s) {
        case GOAL_STATUS_ACTIVE: return "Active";
        case GOAL_STATUS_COMPLETED: return "Completed";
        case GOAL_STATUS_PAUSED: return "Paused";
        case GOAL_STATUS_ARCHIVED: return "Archived";
    }
    return "Unknown";
}

static void free_data(goals_page *p) {
    goal_list_free(p->goals);
    free(p->saved);
    free(p->saved_ok);
    p->goals = NULL;
    p->goal_count = 0;
    p->saved = NULL;
    p->saved_ok = NULL;
}

static int compare_goals(const void *a, const void *b) {
    const financial_goal *ga = (const financial_goal *)a;
    const financial_goal *gb = (const financial_goal *)b;
    /* default sort by status then id desc handled by query; this is used for extra modes */
    (void)ga; (void)gb; return 0;
}

static void reload(goals_page *p) {
    free_data(p);
    p->notice[0] = '\0';
    char err[PAGE_ERR_CAP] = { 0 };
    if (goal_list(p->db, &p->goals, &p->goal_count, err, sizeof err) != REPO_OK) {
        snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "Goals could not be loaded.");
        p->goal_count = 0;
    }
    if (p->goal_count > 0) {
        p->saved = calloc((size_t)p->goal_count, sizeof *p->saved);
        p->saved_ok = calloc((size_t)p->goal_count, sizeof *p->saved_ok);
        for (int i = 0; i < p->goal_count; i++) {
            goal_entry *entries = NULL; int count = 0;
            if (goal_entry_list(p->db, p->goals[i].id, &entries, &count, NULL, 0) == REPO_OK) {
                p->saved[i] = goal_service_saved_amount(entries, count);
                p->saved_ok[i] = true;
                goal_entry_list_free(entries);
            }
        }
    }

    /* sorting */
    if (p->sort_mode == 1) {
        /* target date: goals with date first ascending, then no date */
        for (int i = 0; i < p->goal_count; i++) {
            for (int j = i + 1; j < p->goal_count; j++) {
                bool ai = p->goals[i].target_date[0] != '\0';
                bool aj = p->goals[j].target_date[0] != '\0';
                bool swap = false;
                if (ai && aj) swap = strcmp(p->goals[i].target_date, p->goals[j].target_date) > 0;
                else if (!ai && aj) swap = true;
                if (swap) {
                    financial_goal tg = p->goals[i]; p->goals[i] = p->goals[j]; p->goals[j] = tg;
                    int64_t ts = p->saved[i]; p->saved[i] = p->saved[j]; p->saved[j] = ts;
                    bool to = p->saved_ok[i]; p->saved_ok[i] = p->saved_ok[j]; p->saved_ok[j] = to;
                }
            }
        }
    } else if (p->sort_mode == 2) {
        for (int i = 0; i < p->goal_count; i++) {
            for (int j = i + 1; j < p->goal_count; j++) {
                int pi = goal_service_percent(p->goals[i].target_amount, p->saved[i]);
                int pj = goal_service_percent(p->goals[j].target_amount, p->saved[j]);
                if (pi < pj) {
                    financial_goal tg = p->goals[i]; p->goals[i] = p->goals[j]; p->goals[j] = tg;
                    int64_t ts = p->saved[i]; p->saved[i] = p->saved[j]; p->saved[j] = ts;
                    bool to = p->saved_ok[i]; p->saved_ok[i] = p->saved_ok[j]; p->saved_ok[j] = to;
                }
            }
        }
    }

    if (p->selected_idx >= p->goal_count) p->selected_idx = p->goal_count > 0 ? p->goal_count - 1 : 0;
    p->dirty = false;
    (void)compare_goals;
}

goals_page *goals_page_create(database *db, char *err, size_t err_cap) {
    goals_page *p = calloc(1, sizeof *p);
    if (!p) { if (err && err_cap > 0) snprintf(err, err_cap, "Not enough memory."); return NULL; }
    p->db = db;
    p->dirty = true;
    p->form_status_idx = 0;
    p->form_currency_idx = 0;
    return p;
}

void goals_page_destroy(goals_page *p) {
    if (!p) return;
    free_data(p);
    free(p);
}

void goals_page_mark_dirty(goals_page *p) { if (p) p->dirty = true; }

static bool goal_matches_filter(const goals_page *p, int i) {
    if (p->status_filter == 0) return true;
    int want = p->status_filter - 1;
    return (int)p->goals[i].status == want;
}

static int find_goal_index(goals_page *p, int64_t id) {
    for (int i = 0; i < p->goal_count; i++) if (p->goals[i].id == id) return i;
    return -1;
}

static void open_new_goal(goals_page *p) {
    p->form_open = true; p->form_editing = false; p->form_tried = false;
    p->form_id = 0;
    p->form_name[0] = '\0'; p->form_desc[0] = '\0'; p->form_target[0] = '\0';
    p->form_currency_idx = 0;     p->form_date = (cui_date){ 0, 0, 0 };
    p->form_status_idx = 0;
}

static void open_edit_goal(goals_page *p, const financial_goal *g) {
    p->form_open = true; p->form_editing = true; p->form_tried = false;
    p->form_id = g->id;
    snprintf(p->form_name, sizeof p->form_name, "%s", g->name);
    snprintf(p->form_desc, sizeof p->form_desc, "%s", g->description);
    snprintf(p->form_target, sizeof p->form_target, "%lld", (long long)g->target_amount);
    p->form_currency_idx = 0;
    for (int i = 0; i < 3; i++) if (strcmp(currency_items[i], g->currency) == 0) p->form_currency_idx = i;
    p->form_date = g->target_date[0] ? iso_to_date(g->target_date) : (cui_date){ 0, 0, 0 };
    p->form_status_idx = (int)g->status;
    if (p->form_status_idx < 0 || p->form_status_idx > 3) p->form_status_idx = 0;
}

static void open_new_entry(goals_page *p, int64_t goal_id) {
    p->entry_open = true; p->entry_editing = false; p->entry_tried = false;
    p->entry_id = 0; p->entry_goal_id = goal_id;
    p->entry_kind_idx = 0; p->entry_amount[0] = '\0';
    p->entry_date = cui_date_today(); p->entry_note[0] = '\0'; p->entry_error[0] = '\0';
}

static void draw_goal_form(cui_ctx *ui, goals_page *p) {
    cui_dialog(ui, p->form_editing ? "Edit goal" : "New goal", &p->form_open, .width = 480) {
        cui_input(ui, "goal-name", p->form_name, sizeof p->form_name, .label = "Name", .placeholder = "For example: New laptop");
        cui_input(ui, "goal-desc", p->form_desc, sizeof p->form_desc, .label = "Description (optional)");
        cui_input(ui, "goal-target", p->form_target, sizeof p->form_target, .label = "Target amount");
        cui_select(ui, "goal-currency", currency_items, 3, &p->form_currency_idx, .label = "Currency");
        cui_row(ui, .gap = 8, .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_BETWEEN, .width = CUI_FILL) {
            cui_text(ui, "Target date", .font = CUI_FONT_MEDIUM, .size = 13);
            if (p->form_date.year > 0 && cui_button(ui, "Clear date", .variant = CUI_BUTTON_GHOST, .size = CUI_SIZE_SM)) {
                p->form_date = (cui_date){ 0, 0, 0 };
            }
        }
        cui_date_picker(ui, "goal-date", &p->form_date, .width = CUI_FILL);
        cui_select(ui, "goal-status", status_items, 4, &p->form_status_idx, .label = "Status");
        if (p->form_tried) {
            cui_text(ui, "Check the fields and try again.", .size = 12, .color = CUI_COLOR_DANGER);
        }
        cui_dialog_footer(ui) {
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, "Cancel")) p->form_open = false;
                if (cui_button(ui, p->form_editing ? "Save" : "Create", .variant = CUI_BUTTON_PRIMARY)) {
                    financial_goal g;
                    memset(&g, 0, sizeof g);
                    g.id = p->form_id;
                    snprintf(g.name, sizeof g.name, "%s", p->form_name);
                    snprintf(g.description, sizeof g.description, "%s", p->form_desc);
                    g.target_amount = (int64_t)strtoll(p->form_target, NULL, 10);
                    snprintf(g.currency, sizeof g.currency, "%s", currency_items[p->form_currency_idx]);
                    if (p->form_date.year > 0) date_to_iso(p->form_date, g.target_date, sizeof g.target_date);
                    else g.target_date[0] = '\0';
                    g.status = (goal_status)p->form_status_idx;
                    char err[PAGE_ERR_CAP] = { 0 };
                    repo_status st = p->form_editing ? goal_service_update(p->db, &g, err, sizeof err)
                                                     : goal_service_create(p->db, &g, err, sizeof err);
                    if (st == REPO_OK) {
                        p->form_open = false;
                        p->dirty = true;
                        cui_toast(ui, p->form_editing ? "Goal updated" : "Goal created", .tone = CUI_TONE_SUCCESS);
                    } else {
                        p->form_tried = true;
                        snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "Could not save the goal.");
                    }
                }
            }
        }
    }
}

static void draw_entry_form(cui_ctx *ui, goals_page *p) {
    cui_dialog(ui, p->entry_editing ? "Edit entry" : "Add entry", &p->entry_open, .width = 440) {
        cui_select(ui, "entry-kind", entry_kind_items, 2, &p->entry_kind_idx, .label = "Type");
        cui_input(ui, "entry-amount", p->entry_amount, sizeof p->entry_amount, .label = "Amount");
        cui_date_picker(ui, "entry-date", &p->entry_date, .label = "Date");
        cui_input(ui, "entry-note", p->entry_note, sizeof p->entry_note, .label = "Note (optional)");
        if (p->entry_error[0]) cui_alert(ui, p->entry_error, .tone = CUI_TONE_DANGER);
        cui_dialog_footer(ui) {
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, "Cancel")) p->entry_open = false;
                if (cui_button(ui, "Save", .variant = CUI_BUTTON_PRIMARY)) {
                    int64_t amount = (int64_t)strtoll(p->entry_amount, NULL, 10);
                    char date[11]; date_to_iso(p->entry_date, date, sizeof date);
                    char err[PAGE_ERR_CAP] = { 0 };
                    repo_status st;
                    if (p->entry_editing) {
                        goal_entry e; memset(&e, 0, sizeof e);
                        e.id = p->entry_id; e.kind = (goal_entry_kind)p->entry_kind_idx;
                        e.amount = amount; snprintf(e.date, sizeof e.date, "%s", date);
                        snprintf(e.note, sizeof e.note, "%s", p->entry_note);
                        st = goal_service_update_entry(p->db, &e, err, sizeof err);
                    } else {
                        st = goal_service_add_entry(p->db, p->entry_goal_id, (goal_entry_kind)p->entry_kind_idx,
                                                    amount, date, p->entry_note, NULL, err, sizeof err);
                    }
                    if (st == REPO_OK) {
                        p->entry_open = false; p->dirty = true;
                        cui_toast(ui, "Entry saved", .tone = CUI_TONE_SUCCESS);
                    } else {
                        snprintf(p->entry_error, sizeof p->entry_error, "%s", err[0] ? err : "Could not save the entry.");
                    }
                }
            }
        }
    }
}

static void draw_delete_goal_dialog(cui_ctx *ui, goals_page *p) {
    cui_dialog(ui, "Delete goal", &p->delete_goal_open, .width = 420) {
        cui_text(ui, "This will delete the goal and all its entries.", .color = CUI_COLOR_TEXT_SECONDARY);
        char msg[160]; snprintf(msg, sizeof msg, "Delete \"%s\"?", p->delete_goal_name);
        cui_text(ui, msg, .font = CUI_FONT_MEDIUM);
        cui_dialog_footer(ui) {
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, "Cancel")) p->delete_goal_open = false;
                if (cui_button(ui, "Delete", .variant = CUI_BUTTON_DANGER)) {
                    char err[PAGE_ERR_CAP] = { 0 };
                    if (goal_service_delete(p->db, p->delete_goal_id, err, sizeof err) == REPO_OK) {
                        p->delete_goal_open = false; p->dirty = true;
                        cui_toast(ui, "Goal deleted", .tone = CUI_TONE_SUCCESS);
                    } else {
                        p->delete_goal_open = false;
                        cui_toast(ui, err[0] ? err : "Could not delete the goal.", .tone = CUI_TONE_DANGER);
                    }
                }
            }
        }
    }
}

static void draw_delete_entry_dialog(cui_ctx *ui, goals_page *p) {
    cui_dialog(ui, "Delete entry", &p->delete_entry_open, .width = 400) {
        cui_text(ui, "Delete this entry?", .color = CUI_COLOR_TEXT_SECONDARY);
        cui_dialog_footer(ui) {
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, "Cancel")) p->delete_entry_open = false;
                if (cui_button(ui, "Delete", .variant = CUI_BUTTON_DANGER)) {
                    char err[PAGE_ERR_CAP] = { 0 };
                    if (goal_service_delete_entry(p->db, p->delete_entry_id, err, sizeof err) == REPO_OK) {
                        p->delete_entry_open = false; p->dirty = true;
                        cui_toast(ui, "Entry deleted", .tone = CUI_TONE_SUCCESS);
                    } else {
                        p->delete_entry_open = false;
                        cui_toast(ui, err[0] ? err : "Could not delete the entry.", .tone = CUI_TONE_DANGER);
                    }
                }
            }
        }
    }
}

void goals_page_draw(cui_ctx *ui, goals_page *p, bool narrow) {
    if (p->dirty) reload(p);

    float pad = narrow ? 16.0f : 32.0f;
    cui_scroll(ui, .id = "goals-scroll", .width = CUI_FILL, .height = CUI_FILL, .pad = pad, .gap = 14, .fade_edges = true) {
        if (p->notice[0]) cui_alert(ui, p->notice, .tone = CUI_TONE_DANGER);
        if (p->status[0]) cui_alert(ui, p->status, .tone = CUI_TONE_SUCCESS);

        cui_row(ui, .width = CUI_FILL, .gap = 10, .align = CUI_ALIGN_CENTER) {
            cui_text(ui, "Financial goals", .font = CUI_FONT_MEDIUM, .size = 16);
            cui_spacer(ui);
            if (cui_button(ui, "New goal", .variant = CUI_BUTTON_PRIMARY)) open_new_goal(p);
        }

        cui_row(ui, .width = CUI_FILL, .gap = 10, .align = CUI_ALIGN_END) {
            cui_select(ui, "goals-filter", filter_items, 5, &p->status_filter, .label = "Status");
            cui_select(ui, "goals-sort", sort_items, 3, &p->sort_mode, .label = "Sort");
            if (cui_button(ui, "Apply")) p->dirty = true;
        }

        /* Goals list */
        int shown = 0;
        for (int i = 0; i < p->goal_count; i++) {
            if (!goal_matches_filter(p, i)) continue;
            shown++;
            const financial_goal *g = &p->goals[i];
            cui_push_id_int(ui, (int)g->id + 100000);
            int64_t saved = p->saved_ok && p->saved_ok[i] ? p->saved[i] : 0;
            int pct = goal_service_percent(g->target_amount, saved);
            char saved_buf[64], target_buf[64], line[220];
            money_format(saved, false, saved_buf, sizeof saved_buf);
            money_format(g->target_amount, false, target_buf, sizeof target_buf);

            cui_card(ui, .width = CUI_FILL, .pad = 14, .gap = 6) {
                cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER) {
                    cui_text(ui, g->name, .font = CUI_FONT_MEDIUM, .size = 14);
                    cui_spacer(ui);
                    cui_text(ui, status_name(g->status), .size = 12, .color = CUI_COLOR_TEXT_MUTED);
                }
                if (g->description[0]) cui_text(ui, g->description, .size = 12, .color = CUI_COLOR_TEXT_SECONDARY);
                snprintf(line, sizeof line, "%s / %s %s (%d%%)", saved_buf, target_buf, g->currency, pct);
                cui_text(ui, line, .size = 12);
                cui_progress(ui, (float)pct / 100.0f, .height = 8);
                if (g->target_date[0]) {
                    char tline[80];
                    snprintf(tline, sizeof tline, "Target date: %s", g->target_date);
                    cui_text(ui, tline, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
                }
                cui_row(ui, .gap = 8) {
                    if (cui_button(ui, "Details")) p->selected_idx = i;
                    if (cui_button(ui, "Edit")) open_edit_goal(p, g);
                    if (cui_button(ui, "Archive")) { goal_service_archive(p->db, g->id, NULL, 0); p->dirty = true; }
                    if (cui_button(ui, "Delete", .variant = CUI_BUTTON_DANGER)) {
                        p->delete_entry_open = false;
                        p->delete_goal_id = g->id;
                        snprintf(p->delete_goal_name, sizeof p->delete_goal_name, "%s", g->name);
                        p->delete_goal_open = true;
                    }
                }
            }
            cui_pop_id(ui);
        }
        if (shown == 0) {
            cui_card(ui, .width = CUI_FILL, .pad = 16) {
                cui_text(ui, "No goals to show.", .color = CUI_COLOR_TEXT_MUTED);
            }
        }

        /* Detail */
        if (p->selected_idx >= 0 && p->selected_idx < p->goal_count) {
            const financial_goal *g = &p->goals[p->selected_idx];
            /* Make sure selected is visible in filter? show anyway */
            int64_t saved = p->saved_ok && p->saved_ok[p->selected_idx] ? p->saved[p->selected_idx] : 0;
            int64_t remaining = goal_service_remaining(g->target_amount, saved);
            int pct = goal_service_percent(g->target_amount, saved);
            char saved_buf[64], target_buf[64], rem_buf[64], line[220];
            money_format(saved, false, saved_buf, sizeof saved_buf);
            money_format(g->target_amount, false, target_buf, sizeof target_buf);
            money_format(remaining, false, rem_buf, sizeof rem_buf);

            cui_card(ui, .width = CUI_FILL, .pad = 16, .gap = 8) {
                cui_text(ui, "Goal details", .font = CUI_FONT_MEDIUM, .size = 15);
                snprintf(line, sizeof line, "%s", g->name);
                cui_text(ui, line, .font = CUI_FONT_MEDIUM);
                snprintf(line, sizeof line, "Saved: %s %s / Target: %s %s", saved_buf, g->currency, target_buf, g->currency);
                cui_text(ui, line);
                snprintf(line, sizeof line, "Remaining: %s %s   Progress: %d%%", rem_buf, g->currency, pct);
                cui_text(ui, line, .color = CUI_COLOR_TEXT_SECONDARY);
                cui_progress(ui, (float)pct / 100.0f, .height = 10);

                if (g->target_date[0]) {
                    char today[11]; iso_today(today, sizeof today);
                    snprintf(line, sizeof line, "Target date: %s", g->target_date);
                    cui_text(ui, line, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
                    int64_t wk = 0, mo = 0;
                    if (goal_service_estimate_weekly(remaining, g->target_date, today, &wk)) {
                        char wb[48]; money_format(wk, false, wb, sizeof wb);
                        snprintf(line, sizeof line, "Estimated needed per week: %s %s", wb, g->currency);
                        cui_text(ui, line, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
                    }
                    if (goal_service_estimate_monthly(remaining, g->target_date, today, &mo)) {
                        char mb[48]; money_format(mo, false, mb, sizeof mb);
                        snprintf(line, sizeof line, "Estimated needed per month: %s %s", mb, g->currency);
                        cui_text(ui, line, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
                    }
                } else {
                    cui_text(ui, "No target date set.", .size = 12, .color = CUI_COLOR_TEXT_MUTED);
                }

                if (cui_button(ui, "Add contribution / withdrawal", .variant = CUI_BUTTON_PRIMARY)) {
                    open_new_entry(p, g->id);
                }

                /* Entries */
                goal_entry *entries = NULL; int count = 0;
                if (goal_entry_list(p->db, g->id, &entries, &count, NULL, 0) == REPO_OK) {
                    if (count == 0) {
                        cui_text(ui, "No entries yet.", .size = 12, .color = CUI_COLOR_TEXT_MUTED);
                    } else {
                        for (int ei = 0; ei < count; ei++) {
                            cui_push_id_int(ui, (int)entries[ei].id + 200000);
                            char ab[48]; money_format(entries[ei].amount, false, ab, sizeof ab);
                            char eline[260];
                            snprintf(eline, sizeof eline, "%s  %s  %s %s%s%s",
                                     entries[ei].date,
                                     entries[ei].kind == GOAL_ENTRY_CONTRIBUTION ? "Contribution" : "Withdrawal",
                                     ab, g->currency,
                                     entries[ei].note[0] ? " - " : "",
                                     entries[ei].note);
                            cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER) {
                                cui_text(ui, eline, .size = 12);
                                cui_spacer(ui);
                                if (cui_button(ui, "Delete")) {
                                    p->delete_goal_open = false;
                                    p->delete_entry_id = entries[ei].id;
                                    p->delete_entry_open = true;
                                }
                            }
                            cui_pop_id(ui);
                        }
                    }
                    goal_entry_list_free(entries);
                }
            }
        }
    }

    draw_goal_form(ui, p);
    draw_entry_form(ui, p);
    draw_delete_goal_dialog(ui, p);
    draw_delete_entry_dialog(ui, p);
}
