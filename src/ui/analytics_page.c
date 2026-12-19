#include "ui/analytics_page.h"

#include "core/date.h"
#include "core/money.h"
#include "repositories/category_repository.h"
#include "services/category_service.h"
#include "repositories/transaction_repository.h"
#include "services/transaction_service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE_ERR_CAP 256
#define MONEY_TEXT_MAX 40

struct analytics_page {
    database *db;

    category *categories;
    int category_count;

    int *year_values;
    const char **year_items;
    int year_item_count;
    int year_idx;
    int view_year;

    bool has_tx;

    month_totals *months;
    int month_count;

    category_spending *spending;
    int spending_count;

    int64_t year_income;
    int64_t year_expense;
    int64_t year_net;

    int64_t prev_income;
    int64_t prev_expense;
    int64_t prev_net;

    bool dirty;
    char notice[PAGE_ERR_CAP];
};

static void free_data(analytics_page *p) {
    category_list_free(p->categories);
    free(p->year_values);
    if (p->year_items) {
        for (int i = 0; i < p->year_item_count; i++) free((void *)p->year_items[i]);
        free(p->year_items);
    }
    month_totals_free(p->months);
    category_spending_free(p->spending);
    p->categories = NULL;
    p->category_count = 0;
    p->year_values = NULL;
    p->year_items = NULL;
    p->year_item_count = 0;
    p->months = NULL;
    p->month_count = 0;
    p->spending = NULL;
    p->spending_count = 0;
    p->year_income = p->year_expense = p->year_net = 0;
    p->prev_income = p->prev_expense = p->prev_net = 0;
    p->has_tx = false;
}

static const char *category_name(const analytics_page *p, int64_t id) {
    if (id == 0) return "No category";
    for (int i = 0; i < p->category_count; i++) {
        if (p->categories[i].id == id) return p->categories[i].name;
    }
    return "Unknown category";
}

static void reload(analytics_page *p) {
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

    bool has_any = false;
    int min_year = 0, max_year = 0;
    err[0] = '\0';
    if (transaction_service_year_bounds(p->db, &has_any, &min_year, &max_year, err, sizeof err) == REPO_OK) {
        p->has_tx = has_any;
    } else {
        snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "Transaction years could not be loaded.");
    }

    /* Build year list. */
    if (has_any && min_year >= 1 && max_year >= min_year) {
        int count = max_year - min_year + 1;
        p->year_values = calloc((size_t)count, sizeof *p->year_values);
        p->year_items = calloc((size_t)count, sizeof *p->year_items);
        if (p->year_values && p->year_items) {
            for (int i = 0; i < count; i++) {
                int y = max_year - i;
                p->year_values[i] = y;
                char buf[8];
                int n = snprintf(buf, sizeof buf, "%d", y);
                char *s = malloc((size_t)n + 1);
                if (s) memcpy(s, buf, (size_t)n + 1);
                p->year_items[i] = s;
                p->year_item_count++;
            }
        }
    } else {
        cui_date today = cui_date_today();
        int y = today.year >= 1 && today.year <= 9999 ? today.year : 2026;
        p->year_values = calloc(1, sizeof *p->year_values);
        p->year_items = calloc(1, sizeof *p->year_items);
        if (p->year_values && p->year_items) {
            p->year_values[0] = y;
            char buf[8];
            int n = snprintf(buf, sizeof buf, "%d", y);
            char *s = malloc((size_t)n + 1);
            if (s) memcpy(s, buf, (size_t)n + 1);
            p->year_items[0] = s;
            p->year_item_count = 1;
        }
    }

    /* Keep selected year valid. */
    if (p->year_item_count > 0) {
        bool ok = false;
        for (int i = 0; i < p->year_item_count; i++) {
            if (p->year_values[i] == p->view_year) { ok = true; break; }
        }
        if (!ok) p->view_year = p->year_values[0];
    }

    /* Load monthly totals (all years). */
    err[0] = '\0';
    month_totals *mt = NULL;
    int mc = 0;
    if (transaction_service_monthly_totals(p->db, &mt, &mc, err, sizeof err) == REPO_OK) {
        p->months = mt;
        p->month_count = mc;
    } else {
        snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "Monthly totals could not be loaded.");
    }

    /* Selected year totals. */
    int64_t inc = 0, exp = 0;
    char from[16], to[16];
    snprintf(from, sizeof from, "%d-01-01", p->view_year);
    snprintf(to, sizeof to, "%d-12-31", p->view_year);
    err[0] = '\0';
    if (transaction_service_period_totals(p->db, from, to, &inc, &exp, NULL, err, sizeof err) == REPO_OK) {
        p->year_income = inc;
        p->year_expense = exp;
        p->year_net = inc - exp;
    }

    /* Previous year totals. */
    snprintf(from, sizeof from, "%d-01-01", p->view_year - 1);
    snprintf(to, sizeof to, "%d-12-31", p->view_year - 1);
    err[0] = '\0';
    int64_t pinc = 0, pexp = 0;
    if (transaction_service_period_totals(p->db, from, to, &pinc, &pexp, NULL, err, sizeof err) == REPO_OK) {
        p->prev_income = pinc;
        p->prev_expense = pexp;
        p->prev_net = pinc - pexp;
    }

    /* Category breakdown for selected year. */
    err[0] = '\0';
    category_spending *sp = NULL;
    int sc = 0;
    if (transaction_service_expense_by_category(p->db, from, to, &sp, &sc, err, sizeof err) == REPO_OK
        && snprintf(from, sizeof from, "%d-01-01", p->view_year) >= 0) {
        /* reload from/to for selected year (from was overwritten) */
    }
    /* redo correctly */
    snprintf(from, sizeof from, "%d-01-01", p->view_year);
    snprintf(to, sizeof to, "%d-12-31", p->view_year);
    category_spending_free(sp);
    sp = NULL; sc = 0;
    err[0] = '\0';
    if (transaction_service_expense_by_category(p->db, from, to, &sp, &sc, err, sizeof err) == REPO_OK) {
        p->spending = sp;
        p->spending_count = sc;
    }

    p->dirty = false;
}

analytics_page *analytics_page_create(database *db, char *err, size_t err_cap) {
    analytics_page *p = calloc(1, sizeof *p);
    if (!p) {
        if (err && err_cap > 0) snprintf(err, err_cap, "Not enough memory to open the analytics page.");
        return NULL;
    }
    p->db = db;
    cui_date today = cui_date_today();
    p->view_year = today.year >= 1 && today.year <= 9999 ? today.year : 2026;
    p->dirty = true;
    return p;
}

void analytics_page_destroy(analytics_page *p) {
    if (!p) return;
    free_data(p);
    free(p);
}

void analytics_page_mark_dirty(analytics_page *p) {
    if (p) p->dirty = true;
}

static void draw_year_selector(cui_ctx *ui, analytics_page *p) {
    if (p->year_item_count > 0) {
        p->year_idx = 0;
        for (int i = 0; i < p->year_item_count; i++) {
            if (p->year_values[i] == p->view_year) { p->year_idx = i; break; }
        }
        if (cui_select(ui, "an-year", (const char *const *)p->year_items, p->year_item_count, &p->year_idx,
                       .label = "Year", .width = CUI_PX(120))) {
            if (p->year_idx >= 0 && p->year_idx < p->year_item_count) {
                p->view_year = p->year_values[p->year_idx];
                p->dirty = true;
            }
        }
    }
}

void analytics_page_draw(cui_ctx *ui, analytics_page *p, bool narrow) {
    if (p->dirty) reload(p);

    float pad = narrow ? 16.0f : 32.0f;
    cui_scroll(ui, .id = "analytics-scroll", .width = CUI_FILL, .height = CUI_FILL, .pad = pad, .gap = 14,
               .fade_edges = true) {
        if (p->notice[0]) cui_alert(ui, p->notice, .tone = CUI_TONE_DANGER);

        cui_row(ui, .width = CUI_FILL, .gap = 10, .align = CUI_ALIGN_CENTER, .wrap = true) {
            draw_year_selector(ui, p);
            cui_spacer(ui);
            char scope[128];
            snprintf(scope, sizeof scope, "All accounts · %d", p->view_year);
            cui_text(ui, scope, .size = 12, .color = CUI_COLOR_TEXT_MUTED, .nowrap = true);
        }

        if (!p->has_tx) {
            cui_card(ui, .width = CUI_FILL, .pad = 24) {
                cui_empty_state(ui, "No transactions yet", .icon = CUI_ICON_CHART_BAR,
                                .description = "Record income and expenses to see monthly and yearly analytics.");
            }
            return;
        }

        /* Year metrics */
        char inc[MONEY_TEXT_MAX], exp[MONEY_TEXT_MAX], net[MONEY_TEXT_MAX];
        money_format(p->year_income, false, inc, sizeof inc);
        money_format(p->year_expense, false, exp, sizeof exp);
        money_format(p->year_net, true, net, sizeof net);
        cui_row(ui, .width = CUI_FILL, .gap = 12, .align = CUI_ALIGN_STRETCH) {
            cui_metric(ui, "Income", inc, .icon = CUI_ICON_TRENDING_UP, .width = CUI_GROW(1));
            cui_metric(ui, "Expenses", exp, .icon = CUI_ICON_TRENDING_DOWN, .width = CUI_GROW(1));
            cui_metric(ui, "Net", net, .icon = CUI_ICON_CHART_BAR, .width = CUI_GROW(1));
        }

        /* Comparison with previous year */
        cui_card(ui, .width = CUI_FILL, .pad = 16, .gap = 8) {
            cui_text(ui, "Comparison with previous year", .font = CUI_FONT_MEDIUM, .size = 15);
            int64_t d_inc = p->year_income - p->prev_income;
            int64_t d_exp = p->year_expense - p->prev_expense;
            int64_t d_net = p->year_net - p->prev_net;
            char a[MONEY_TEXT_MAX], b[MONEY_TEXT_MAX], c[MONEY_TEXT_MAX];
            char da[MONEY_TEXT_MAX], db[MONEY_TEXT_MAX], dc[MONEY_TEXT_MAX];
            money_format(p->prev_income, false, a, sizeof a);
            money_format(p->prev_expense, false, b, sizeof b);
            money_format(p->prev_net, true, c, sizeof c);
            money_format(d_inc, true, da, sizeof da);
            money_format(d_exp, true, db, sizeof db);
            money_format(d_net, true, dc, sizeof dc);
            char line[256];
            snprintf(line, sizeof line, "%d: income %s, expenses %s, net %s", p->view_year - 1, a, b, c);
            cui_text(ui, line, .size = 12, .color = CUI_COLOR_TEXT_SECONDARY);
            snprintf(line, sizeof line, "Change: income %s, expenses %s, net %s", da, db, dc);
            cui_text(ui, line, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
        }

        /* Monthly chart */
        cui_card(ui, .width = CUI_FILL, .pad = 16, .gap = 8) {
            cui_text(ui, "Monthly income and expenses", .font = CUI_FONT_MEDIUM, .size = 15);
            /* Build 12-month arrays. */
            int64_t minc[12] = { 0 }, mexp[12] = { 0 };
            for (int i = 0; i < p->month_count; i++) {
                if (p->months[i].year == p->view_year) {
                    int m = p->months[i].month;
                    if (m >= 1 && m <= 12) {
                        minc[m - 1] = p->months[i].income;
                        mexp[m - 1] = p->months[i].expense;
                    }
                }
            }
            float *inc_arr = calloc(12, sizeof *inc_arr);
            float *exp_arr = calloc(12, sizeof *exp_arr);
            const char **labels = calloc(12, sizeof *labels);
            char (*lab)[16] = calloc(12, sizeof *lab);
            if (inc_arr && exp_arr && labels && lab) {
                bool any = false;
                static const char *mon[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
                for (int i = 0; i < 12; i++) {
                    inc_arr[i] = (float)minc[i];
                    exp_arr[i] = (float)mexp[i];
                    snprintf(lab[i], 16, "%s", mon[i]);
                    labels[i] = lab[i];
                    if (minc[i] != 0 || mexp[i] != 0) any = true;
                }
                if (any) {
                    cui_series series[2] = {
                        { "Income", inc_arr, 12, CUI_COLOR_SUCCESS },
                        { "Expenses", exp_arr, 12, CUI_COLOR_DANGER },
                    };
                    cui_line_chart(ui, "an-monthly", series, 2, .labels = (const char *const *)labels, .label_count = 12,
                                   .height = 220, .format = "%.0f");
                } else {
                    cui_text(ui, "No income or expenses in this year.", .color = CUI_COLOR_TEXT_MUTED);
                }
            }
            free(inc_arr);
            free(exp_arr);
            free(labels);
            free(lab);
        }

        /* Category breakdown */
        cui_card(ui, .width = CUI_FILL, .pad = 16, .gap = 8) {
            cui_text(ui, "Spending by category", .font = CUI_FONT_MEDIUM, .size = 15);
            if (p->spending_count == 0) {
                cui_text(ui, "No expenses in this year.", .color = CUI_COLOR_TEXT_MUTED);
            } else {
                int64_t total = p->year_expense;
                for (int i = 0; i < p->spending_count; i++) {
                    const category_spending *cs = &p->spending[i];
                    float share = total > 0 ? (float)((double)cs->amount / (double)total) : 0.0f;
                    if (share < 0.0f) share = 0.0f;
                    if (share > 1.0f) share = 1.0f;
                    char amt[MONEY_TEXT_MAX];
                    money_format(cs->amount, false, amt, sizeof amt);
                    cui_push_id_int(ui, (int)cs->category_id);
                    cui_column(ui, .width = CUI_FILL, .gap = 4) {
                        cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER) {
                            cui_text(ui, category_name(p, cs->category_id), .size = 13, .width = CUI_FILL, .nowrap = true);
                            cui_text(ui, amt, .font = CUI_FONT_MEDIUM, .size = 13, .tabular = true, .nowrap = true);
                        }
                        cui_progress(ui, share, .height = 6, .tone = CUI_TONE_ACCENT);
                    }
                    cui_pop_id(ui);
                }
            }
        }

        /* Yearly summary table */
        cui_card(ui, .width = CUI_FILL, .pad = 16, .gap = 8) {
            cui_text(ui, "Yearly summary", .font = CUI_FONT_MEDIUM, .size = 15);
            /* Aggregate months by year. */
            /* Collect distinct years from months. */
            int years[64];
            int ycount = 0;
            for (int i = 0; i < p->month_count; i++) {
                bool found = false;
                for (int j = 0; j < ycount; j++) if (years[j] == p->months[i].year) { found = true; break; }
                if (!found && ycount < 64) years[ycount++] = p->months[i].year;
            }
            /* sort descending */
            for (int i = 0; i < ycount; i++)
                for (int j = i + 1; j < ycount; j++)
                    if (years[j] > years[i]) { int t = years[i]; years[i] = years[j]; years[j] = t; }
            if (ycount == 0) {
                cui_text(ui, "No yearly data yet.", .color = CUI_COLOR_TEXT_MUTED);
            } else {
                for (int yi = 0; yi < ycount; yi++) {
                    int y = years[yi];
                    int64_t yi_inc = 0, yi_exp = 0;
                    for (int i = 0; i < p->month_count; i++) {
                        if (p->months[i].year == y) {
                            yi_inc += p->months[i].income;
                            yi_exp += p->months[i].expense;
                        }
                    }
                    char a[MONEY_TEXT_MAX], b[MONEY_TEXT_MAX], c[MONEY_TEXT_MAX];
                    money_format(yi_inc, false, a, sizeof a);
                    money_format(yi_exp, false, b, sizeof b);
                    money_format(yi_inc - yi_exp, true, c, sizeof c);
                    char line[256];
                    snprintf(line, sizeof line, "%d: income %s, expenses %s, net %s", y, a, b, c);
                    cui_text(ui, line, .size = 13, .color = (y == p->view_year) ? CUI_COLOR_FOREGROUND : CUI_COLOR_TEXT_SECONDARY);
                }
            }
        }
    }
}