#include "ui/budgets_page.h"

#include "core/date.h"
#include "core/money.h"
#include "repositories/category_repository.h"
#include "repositories/budget_repository.h"
#include "services/budget_service.h"
#include "services/category_service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE_ERR_CAP 256
#define MONEY_TEXT_MAX 40

struct budgets_page {
    database *db;

    budget *budgets;
    int budget_count;
    int64_t *spent;
    bool *spent_ok;
    category *categories;
    int category_count;

    const char **cat_items;
    int *cat_ids;
    int cat_item_count;

    int view_year;
    int view_month;

    int *year_values;
    const char **year_items;
    int year_item_count;
    int year_idx;

    bool dirty;
    char notice[PAGE_ERR_CAP];

    bool form_open;
    bool form_editing;
    bool form_tried;
    int64_t form_id;
    char form_year[8];
    int form_month;
    int form_category_idx;
    char form_amount[MONEY_TEXT_MAX];
    char form_error[PAGE_ERR_CAP];

    bool delete_open;
    int64_t delete_id;
    char delete_name[128];
    char delete_error[PAGE_ERR_CAP];
};

static const char *const month_names[12] = { "January", "February", "March", "April", "May", "June",
                                             "July", "August", "September", "October", "November", "December" };

static void free_data(budgets_page *p) {
    budget_list_free(p->budgets);
    free(p->spent);
    free(p->spent_ok);
    category_list_free(p->categories);
    free(p->cat_items);
    free(p->cat_ids);
    if (p->year_items) {
        for (int i = 0; i < p->year_item_count; i++) free((void *)p->year_items[i]);
        free(p->year_items);
    }
    free(p->year_values);
    p->year_items = NULL;
    p->year_values = NULL;
    p->year_item_count = 0;
    p->budgets = NULL;
    p->budget_count = 0;
    p->spent = NULL;
    p->spent_ok = NULL;
    p->categories = NULL;
    p->category_count = 0;
    p->cat_items = NULL;
    p->cat_ids = NULL;
    p->cat_item_count = 0;
}

static void build_cat_items(budgets_page *p) {
    free(p->cat_items);
    free(p->cat_ids);
    p->cat_items = NULL;
    p->cat_ids = NULL;
    p->cat_item_count = 0;

    int count = 1; /* Overall */
    for (int i = 0; i < p->category_count; i++) {
        if (p->categories[i].kind == CATEGORY_KIND_EXPENSE && !p->categories[i].archived) count++;
    }
    const char **items = calloc((size_t)count, sizeof *items);
    int *ids = calloc((size_t)(count > 1 ? count - 1 : 1), sizeof *ids);
    if (!items || (count > 1 && !ids)) {
        free(items);
        free(ids);
        return;
    }
    items[0] = "Overall (all expenses)";
    int idx = 0;
    for (int i = 0; i < p->category_count; i++) {
        if (p->categories[i].kind == CATEGORY_KIND_EXPENSE && !p->categories[i].archived) {
            items[idx + 1] = p->categories[i].name;
            ids[idx] = (int)p->categories[i].id;
            idx++;
        }
    }
    p->cat_items = items;
    p->cat_ids = ids;
    p->cat_item_count = count;
}

static const char *category_name(const budgets_page *p, int64_t id) {
    if (id == 0) return "Overall";
    for (int i = 0; i < p->category_count; i++) {
        if (p->categories[i].id == id) return p->categories[i].name;
    }
    return "Unknown category";
}

static void reload(budgets_page *p) {
    free_data(p);
    p->notice[0] = '\0';

    char err[PAGE_ERR_CAP] = { 0 };
    category *cats = NULL;
    int cat_count = 0;
    if (category_service_list(p->db, &cats, &cat_count, err, sizeof err) == REPO_OK) {
        p->categories = cats;
        p->category_count = cat_count;
    } else {
        snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "Categories could not be loaded.");
    }
    build_cat_items(p);

    budget *buds = NULL;
    int bcount = 0;
    err[0] = '\0';
    if (budget_service_list(p->db, &buds, &bcount, err, sizeof err) == REPO_OK) {
        p->budgets = buds;
        p->budget_count = bcount;
    } else {
        snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "Budgets could not be loaded.");
    }

    int64_t *spent = bcount > 0 ? calloc((size_t)bcount, sizeof *spent) : NULL;
    bool *ok = bcount > 0 ? calloc((size_t)bcount, sizeof *ok) : NULL;
    if (bcount > 0 && (!spent || !ok)) {
        free(spent);
        free(ok);
        spent = NULL;
        ok = NULL;
    }
    for (int i = 0; i < bcount; i++) {
        err[0] = '\0';
        int64_t s = 0;
        if (budget_service_spent(p->db, &p->budgets[i], &s, err, sizeof err) == REPO_OK) {
            spent[i] = s;
            ok[i] = true;
        } else {
            ok[i] = false;
        }
    }
    p->spent = spent;
    p->spent_ok = ok;

    /* Build the year filter from the years that actually have budgets. When
     * there are none, offer the current year so the page still has a value,
     * without filtering anything out. */
    if (p->year_items) {
        for (int i = 0; i < p->year_item_count; i++) free((void *)p->year_items[i]);
        free(p->year_items);
    }
    free(p->year_values);
    p->year_items = NULL;
    p->year_values = NULL;
    p->year_item_count = 0;

    /* Collect distinct years. */
    int distinct[1024];
    int distinct_count = 0;
    for (int i = 0; i < p->budget_count; i++) {
        bool found = false;
        for (int j = 0; j < distinct_count; j++) {
            if (distinct[j] == p->budgets[i].year) { found = true; break; }
        }
        if (!found && distinct_count < 1024) distinct[distinct_count++] = p->budgets[i].year;
    }
    /* sort descending */
    for (int i = 0; i < distinct_count; i++)
        for (int j = i + 1; j < distinct_count; j++)
            if (distinct[j] > distinct[i]) { int t = distinct[i]; distinct[i] = distinct[j]; distinct[j] = t; }

    if (distinct_count == 0) {
        cui_date today = cui_date_today();
        int y = today.year >= 1 && today.year <= 9999 ? today.year : 2026;
        distinct[0] = y;
        distinct_count = 1;
    }

    p->year_values = calloc((size_t)distinct_count, sizeof *p->year_values);
    p->year_items = calloc((size_t)distinct_count, sizeof *p->year_items);
    if (p->year_values && p->year_items) {
        for (int i = 0; i < distinct_count; i++) {
            p->year_values[i] = distinct[i];
            char buf[8];
            int n = snprintf(buf, sizeof buf, "%d", distinct[i]);
            char *s = malloc((size_t)n + 1);
            if (s) memcpy(s, buf, (size_t)n + 1);
            p->year_items[i] = s;
            p->year_item_count++;
        }
    }

    /* Keep the selected year valid. */
    bool ok_year = false;
    for (int i = 0; i < p->year_item_count; i++) {
        if (p->year_values[i] == p->view_year) { ok_year = true; break; }
    }
    if (!ok_year && p->year_item_count > 0) p->view_year = p->year_values[0];

    p->dirty = false;
}

budgets_page *budgets_page_create(database *db, char *err, size_t err_cap) {
    budgets_page *p = calloc(1, sizeof *p);
    if (!p) {
        if (err && err_cap > 0) snprintf(err, err_cap, "Not enough memory to open the budgets page.");
        return NULL;
    }
    p->db = db;
    cui_date today = cui_date_today();
    p->view_year = today.year >= 1 && today.year <= 9999 ? today.year : 2026;
    p->view_month = today.month >= 1 && today.month <= 12 ? today.month : 1;
    p->year_idx = 0;
    p->dirty = true;
    return p;
}

void budgets_page_destroy(budgets_page *p) {
    if (!p) return;
    free_data(p);
    free(p);
}

void budgets_page_mark_dirty(budgets_page *p) {
    if (p) p->dirty = true;
}

static void open_new_form(budgets_page *p) {
    p->form_editing = false;
    p->form_tried = false;
    p->form_id = 0;
    snprintf(p->form_year, sizeof p->form_year, "%d", p->view_year);
    p->form_month = p->view_month;
    p->form_category_idx = 0;
    snprintf(p->form_amount, sizeof p->form_amount, "0");
    p->form_error[0] = '\0';
    p->form_open = true;
}

static void open_edit_form(budgets_page *p, const budget *b) {
    p->form_editing = true;
    p->form_tried = false;
    p->form_id = b->id;
    snprintf(p->form_year, sizeof p->form_year, "%d", b->year);
    p->form_month = b->month;
    p->form_category_idx = 0;
    if (b->category_id != 0) {
        for (int i = 0; i < p->cat_item_count - 1; i++) {
            if (p->cat_ids[i] == (int)b->category_id) {
                p->form_category_idx = i + 1;
                break;
            }
        }
    }
    snprintf(p->form_amount, sizeof p->form_amount, "%lld", (long long)b->amount);
    p->form_error[0] = '\0';
    p->form_open = true;
}

static void open_delete(budgets_page *p, const budget *b) {
    p->delete_id = b->id;
    if (b->category_id == 0) snprintf(p->delete_name, sizeof p->delete_name, "Overall budget");
    else snprintf(p->delete_name, sizeof p->delete_name, "Budget for %s", category_name(p, b->category_id));
    p->delete_error[0] = '\0';
    p->delete_open = true;
}

static void save_form(cui_ctx *ui, budgets_page *p) {
    p->form_tried = true;
    p->form_error[0] = '\0';

    int year = atoi(p->form_year);
    if (year < 1 || year > 9999) {
        snprintf(p->form_error, sizeof p->form_error, "Enter a valid year.");
        return;
    }
    if (p->form_month < 1 || p->form_month > 12) {
        snprintf(p->form_error, sizeof p->form_error, "Choose a month.");
        return;
    }
    int64_t amount = 0;
    if (!money_parse_amount(p->form_amount, &amount) || amount <= 0) {
        snprintf(p->form_error, sizeof p->form_error, "Enter a positive whole amount.");
        return;
    }
    int64_t category_id = 0;
    if (p->form_category_idx > 0 && p->form_category_idx - 1 < p->cat_item_count - 1) {
        category_id = p->cat_ids[p->form_category_idx - 1];
    }

    budget b = { 0 };
    b.id = p->form_id;
    b.year = year;
    b.month = p->form_month;
    b.category_id = category_id;
    b.amount = amount;

    char err[PAGE_ERR_CAP] = { 0 };
    int64_t new_id = 0;
    repo_status st = p->form_editing ? budget_service_update(p->db, &b, err, sizeof err)
                                     : budget_service_create(p->db, &b, &new_id, err, sizeof err);
    if (st != REPO_OK) {
        snprintf(p->form_error, sizeof p->form_error, "%s", err[0] ? err : "The budget could not be saved.");
        return;
    }
    p->form_open = false;
    p->dirty = true;
    cui_toast(ui, p->form_editing ? "Budget updated" : "Budget added", .tone = CUI_TONE_SUCCESS);
}

static void draw_form_dialog(cui_ctx *ui, budgets_page *p) {
    cui_dialog(ui, p->form_editing ? "Edit budget" : "New budget", &p->form_open, .width = 460) {
        int yf = cui_input(ui, "bud-form-year", p->form_year, sizeof p->form_year, .label = "Year",
                           .placeholder = "2026", .autofocus = true);
        if (yf & CUI_CHANGED) p->form_error[0] = '\0';

        int month_idx = p->form_month - 1;
        if (month_idx < 0) month_idx = 0;
        if (month_idx > 11) month_idx = 11;
        if (cui_select(ui, "bud-form-month", month_names, 12, &month_idx, .label = "Month")) {
            p->form_month = month_idx + 1;
            p->form_error[0] = '\0';
        }

        if (p->cat_item_count > 0) {
            if (p->form_category_idx < 0 || p->form_category_idx >= p->cat_item_count) p->form_category_idx = 0;
            if (cui_select(ui, "bud-form-category", (const char *const *)p->cat_items, p->cat_item_count,
                           &p->form_category_idx, .label = "Scope")) {
                p->form_error[0] = '\0';
            }
        }

        int af = cui_input(ui, "bud-form-amount", p->form_amount, sizeof p->form_amount, .label = "Limit",
                           .placeholder = "0", .suffix = "DZD");
        if (af & CUI_CHANGED) p->form_error[0] = '\0';

        if (p->form_error[0]) cui_alert(ui, p->form_error, .tone = CUI_TONE_DANGER);

        cui_dialog_footer(ui) {
            if (cui_button(ui, "Cancel")) p->form_open = false;
            if (cui_button(ui, p->form_editing ? "Save changes" : "Add budget", .variant = CUI_BUTTON_PRIMARY))
                save_form(ui, p);
        }
    }
}

static void draw_delete_dialog(cui_ctx *ui, budgets_page *p) {
    cui_dialog(ui, "Delete budget", &p->delete_open, .width = 420) {
        cui_text(ui, "This action cannot be undone.", .color = CUI_COLOR_TEXT_SECONDARY);
        char summary[160];
        snprintf(summary, sizeof summary, "Delete %s?", p->delete_name);
        cui_text(ui, summary, .font = CUI_FONT_MEDIUM);
        if (p->delete_error[0]) cui_alert(ui, p->delete_error, .tone = CUI_TONE_DANGER);
        cui_dialog_footer(ui) {
            if (cui_button(ui, "Cancel")) p->delete_open = false;
            if (cui_button(ui, "Delete", .variant = CUI_BUTTON_DANGER)) {
                char err[PAGE_ERR_CAP] = { 0 };
                if (budget_service_delete(p->db, p->delete_id, err, sizeof err) == REPO_OK) {
                    p->delete_open = false;
                    p->dirty = true;
                    cui_toast(ui, "Budget deleted", .tone = CUI_TONE_SUCCESS);
                } else {
                    snprintf(p->delete_error, sizeof p->delete_error, "%s", err[0] ? err : "The budget could not be deleted.");
                }
            }
        }
    }
}

void budgets_page_draw(cui_ctx *ui, budgets_page *p, bool narrow) {
    if (p->dirty) reload(p);

    if (!p->form_open && !p->delete_open && cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_N)) open_new_form(p);

    float pad = narrow ? 16.0f : 32.0f;
    cui_scroll(ui, .id = "budgets-scroll", .width = CUI_FILL, .height = CUI_FILL, .pad = pad, .gap = 14, .fade_edges = true) {
        if (p->notice[0]) cui_alert(ui, p->notice, .tone = CUI_TONE_DANGER);

        /* Period selector */
        cui_row(ui, .width = CUI_FILL, .gap = 10, .align = CUI_ALIGN_CENTER, .wrap = true) {
            int month_idx = p->view_month - 1;
            if (month_idx < 0) month_idx = 0;
            if (month_idx > 11) month_idx = 11;
            if (cui_select(ui, "bud-view-month", month_names, 12, &month_idx, .width = CUI_PX(160))) {
                p->view_month = month_idx + 1;
            }
            /* Year filter from budgets in the database. */
            if (p->year_item_count > 0) {
                p->year_idx = 0;
                for (int i = 0; i < p->year_item_count; i++) {
                    if (p->year_values[i] == p->view_year) { p->year_idx = i; break; }
                }
                if (cui_select(ui, "bud-view-year", (const char *const *)p->year_items, p->year_item_count,
                               &p->year_idx, .width = CUI_PX(110))) {
                    if (p->year_idx >= 0 && p->year_idx < p->year_item_count)
                        p->view_year = p->year_values[p->year_idx];
                }
            }
            cui_spacer(ui);
            if (cui_button(ui, narrow ? "New" : "New budget", .icon = CUI_ICON_PLUS, .variant = CUI_BUTTON_PRIMARY,
                           .tooltip = "New budget", .shortcut = "Ctrl N"))
                open_new_form(p);
        }

        /* List budgets for selected period */
        int shown = 0;
        for (int i = 0; i < p->budget_count; i++) {
            const budget *b = &p->budgets[i];
            if (b->year != p->view_year || b->month != p->view_month) continue;
            shown++;
            cui_card(ui, .width = CUI_FILL, .pad = 16, .gap = 10) {
                char title[128];
                if (b->category_id == 0) snprintf(title, sizeof title, "Overall budget");
                else snprintf(title, sizeof title, "%s", category_name(p, b->category_id));

                int64_t spent = p->spent_ok[i] ? p->spent[i] : 0;
                int64_t remaining = b->amount - spent;
                float progress = b->amount > 0 ? (float)((double)spent / (double)b->amount) : 0.0f;
                if (progress < 0.0f) progress = 0.0f;
                if (progress > 1.0f) progress = 1.0f;

                cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER) {
                    cui_text(ui, title, .font = CUI_FONT_MEDIUM, .size = 15, .width = CUI_FILL, .nowrap = true);
                    if (cui_icon_button(ui, CUI_ICON_PENCIL, .size = CUI_SIZE_SM, .tooltip = "Edit budget"))
                        open_edit_form(p, b);
                    if (cui_icon_button(ui, CUI_ICON_TRASH_2, .size = CUI_SIZE_SM, .tooltip = "Delete budget"))
                        open_delete(p, b);
                }

                char limit_text[MONEY_TEXT_MAX], spent_text[MONEY_TEXT_MAX], rem_text[MONEY_TEXT_MAX];
                money_format(b->amount, false, limit_text, sizeof limit_text);
                money_format(spent, false, spent_text, sizeof spent_text);
                money_format(remaining < 0 ? -remaining : remaining, false, rem_text, sizeof rem_text);

                cui_progress(ui, progress, .height = 8,
                             .tone = (spent > b->amount) ? CUI_TONE_DANGER : CUI_TONE_ACCENT);

                cui_row(ui, .width = CUI_FILL, .gap = 12, .wrap = true, .align = CUI_ALIGN_CENTER) {
                    char line[160];
                    snprintf(line, sizeof line, "Spent: %s DZD", spent_text);
                    cui_text(ui, line, .size = 12, .color = CUI_COLOR_TEXT_SECONDARY);
                    snprintf(line, sizeof line, "Limit: %s DZD", limit_text);
                    cui_text(ui, line, .size = 12, .color = CUI_COLOR_TEXT_SECONDARY);
                    if (spent > b->amount) {
                        snprintf(line, sizeof line, "Over by: %s DZD", rem_text);
                        cui_text(ui, line, .size = 12, .color = CUI_COLOR_DANGER);
                    } else {
                        snprintf(line, sizeof line, "Remaining: %s DZD", rem_text);
                        cui_text(ui, line, .size = 12, .color = CUI_COLOR_SUCCESS);
                    }
                    if (!p->spent_ok[i]) cui_text(ui, "Spent amount unavailable", .size = 12, .color = CUI_COLOR_WARNING);
                }
            }
        }

        if (shown == 0) {
            cui_card(ui, .width = CUI_FILL, .pad = 24) {
                if (cui_empty_state(ui, "No budgets for this month", .icon = CUI_ICON_TARGET,
                                    .description = "Set a spending limit for this month, for all expenses or for one category.",
                                    .action = "New budget"))
                    open_new_form(p);
            }
        }
    }

    draw_form_dialog(ui, p);
    draw_delete_dialog(ui, p);
}