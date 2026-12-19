#include "ui/dashboard_page.h"

#include "core/date.h"
#include "core/money.h"
#include "repositories/account_repository.h"
#include "repositories/category_repository.h"
#include "repositories/transaction_repository.h"
#include "services/account_service.h"
#include "services/category_service.h"
#include "services/transaction_service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE_ERR_CAP 256
#define MONEY_TEXT_MAX 40
#define RECENT_LIMIT 6

/* Period choices. Values match date_period_preset. */
typedef enum dash_period {
    DASH_THIS_MONTH = 0,
    DASH_LAST_MONTH,
    DASH_THIS_YEAR,
    DASH_ALL_TIME
} dash_period;

/* Income and expenses chart: one column group per month with transactions,
 * or per day of one selected month. */
typedef enum dash_flow_mode {
    FLOW_ALL_TIME = 0,
    FLOW_BY_MONTH
} dash_flow_mode;

/* Net worth chart: points for each day of one month or of one week. */
typedef enum dash_worth_unit {
    WORTH_BY_MONTH = 0,
    WORTH_BY_WEEK
} dash_worth_unit;

struct dashboard_page {
    database *db;

    int period; /* dash_period values */
    bool dirty;

    char from[11];
    char to[11];
    char range_text[64];

    char notice[PAGE_ERR_CAP];

    bool total_ok;
    int64_t total_balance;
    bool totals_ok;
    int64_t income;
    int64_t expense;
    int64_t net;
    bool spending_ok;
    category_spending *spending;
    int spending_count;
    bool recent_ok;
    transaction *recent;
    int recent_count;

    account *accounts;
    int account_count;
    category *categories;
    int category_count;

    /* Income and expenses over time (own filter). */
    int flow_mode; /* dash_flow_mode values */
    int flow_year;
    int flow_month; /* 1..12 */
    bool flow_ok;
    month_totals *flow_months;
    int flow_month_count;
    day_totals *flow_days;
    int flow_day_count;

    /* Net worth over time (own filter). */
    int worth_account; /* 0 = all accounts, else account index + 1 */
    int worth_unit;    /* dash_worth_unit values */
    int worth_year;
    int worth_month; /* 1..12 */
    int worth_week;  /* 1..5 */
    bool worth_ok;
    net_worth_point *worth_points;
    int worth_count;
    char worth_range_text[64];
    const char **worth_account_items; /* owned array; strings belong to accounts or are literals */
    int worth_account_item_count;

    /* Year list shared by the chart filters, newest first. */
    int year_min;
    int year_max;
    char **year_items; /* owned strings and array */
    int year_item_count;
};

static const char *const short_month_names[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
static const char *const long_month_names[12] = { "January", "February", "March",     "April",   "May",      "June",
                                                   "July",    "August",   "September", "October", "November", "December" };

/* --- small helpers ------------------------------------------------------ */

static void format_day(const char *iso, char *out, size_t cap) {
    static const char *months[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    if (!date_text_is_valid(iso)) {
        snprintf(out, cap, "%s", iso);
        return;
    }
    int year = (iso[0] - '0') * 1000 + (iso[1] - '0') * 100 + (iso[2] - '0') * 10 + (iso[3] - '0');
    int month = (iso[5] - '0') * 10 + (iso[6] - '0');
    int day = (iso[8] - '0') * 10 + (iso[9] - '0');
    snprintf(out, cap, "%d %s %d", day, months[month - 1], year);
}

static int iso_year(const char *iso) {
    return (iso[0] - '0') * 1000 + (iso[1] - '0') * 100 + (iso[2] - '0') * 10 + (iso[3] - '0');
}

static int iso_month(const char *iso) {
    return (iso[5] - '0') * 10 + (iso[6] - '0');
}

static int iso_day(const char *iso) {
    return (iso[8] - '0') * 10 + (iso[9] - '0');
}

static const char *account_label(const dashboard_page *p, int64_t id) {
    for (int i = 0; i < p->account_count; i++) {
        if (p->accounts[i].id == id) return p->accounts[i].name;
    }
    return "Unknown account";
}

static const char *category_label(const dashboard_page *p, int64_t id) {
    if (id == TRANSACTION_NO_CATEGORY) return "No category";
    for (int i = 0; i < p->category_count; i++) {
        if (p->categories[i].id == id) return p->categories[i].name;
    }
    return "Unknown category";
}

/* --- loading ------------------------------------------------------------ */

static void clear_year_items(dashboard_page *p) {
    if (p->year_items) {
        for (int i = 0; i < p->year_item_count; i++) free(p->year_items[i]);
        free(p->year_items);
    }
    p->year_items = NULL;
    p->year_item_count = 0;
}

static void clear_data(dashboard_page *p) {
    account_list_free(p->accounts);
    category_list_free(p->categories);
    category_spending_free(p->spending);
    transaction_list_free(p->recent);
    month_totals_free(p->flow_months);
    day_totals_free(p->flow_days);
    free(p->worth_points);
    free(p->worth_account_items);
    clear_year_items(p);
    p->accounts = NULL;
    p->account_count = 0;
    p->categories = NULL;
    p->category_count = 0;
    p->spending = NULL;
    p->spending_count = 0;
    p->recent = NULL;
    p->recent_count = 0;
    p->flow_months = NULL;
    p->flow_month_count = 0;
    p->flow_days = NULL;
    p->flow_day_count = 0;
    p->worth_points = NULL;
    p->worth_count = 0;
    p->worth_account_items = NULL;
    p->worth_account_item_count = 0;
    p->worth_range_text[0] = '\0';
    p->total_ok = false;
    p->totals_ok = false;
    p->spending_ok = false;
    p->recent_ok = false;
    p->flow_ok = false;
    p->worth_ok = false;
    p->total_balance = 0;
    p->income = p->expense = p->net = 0;
}

static void note_error(dashboard_page *p, const char *err, const char *fallback) {
    if (!p->notice[0]) snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : fallback);
}

static void clamp_year(dashboard_page *p, int *year, int fallback) {
    if (*year < p->year_min || *year > p->year_max) *year = fallback;
    if (*year < p->year_min) *year = p->year_min;
    if (*year > p->year_max) *year = p->year_max;
}

/* Year choices run from the oldest transaction year (or this year) to the
 * newest transaction year (or this year), newest first. */
static void load_year_items(dashboard_page *p, cui_date today, char *err, size_t err_cap) {
    p->year_min = today.year >= 1 && today.year <= 9999 ? today.year : 1;
    p->year_max = p->year_min;

    bool has_any = false;
    int min_year = 0, max_year = 0;
    repo_status st = transaction_service_year_bounds(p->db, &has_any, &min_year, &max_year, err, err_cap);
    if (st == REPO_OK && has_any) {
        if (min_year >= 1 && min_year <= 9999 && min_year < p->year_min) p->year_min = min_year;
        if (max_year >= 1 && max_year <= 9999 && max_year > p->year_max) p->year_max = max_year;
    } else if (st != REPO_OK) {
        note_error(p, err, "The transaction years could not be loaded.");
    }

    int count = p->year_max - p->year_min + 1;
    char **items = count > 0 ? calloc((size_t)count, sizeof *items) : NULL;
    if (!items) {
        note_error(p, "", "Not enough memory to build the year list.");
    } else {
        p->year_items = items;
        for (int i = 0; i < count; i++) {
            char buf[8];
            int n = snprintf(buf, sizeof buf, "%d", p->year_max - i);
            if (n < 0 || (size_t)n >= sizeof buf) break;
            items[i] = malloc((size_t)n + 1);
            if (!items[i]) break;
            memcpy(items[i], buf, (size_t)n + 1);
            p->year_item_count++;
        }
    }

    int fallback = p->year_min <= today.year && today.year <= p->year_max ? today.year : p->year_max;
    clamp_year(p, &p->flow_year, fallback);
    clamp_year(p, &p->worth_year, fallback);
    if (p->flow_month < 1 || p->flow_month > 12) p->flow_month = today.month >= 1 && today.month <= 12 ? today.month : 1;
    if (p->worth_month < 1 || p->worth_month > 12) p->worth_month = today.month >= 1 && today.month <= 12 ? today.month : 1;
}

static void load_worth_account_items(dashboard_page *p) {
    int count = p->account_count + 1;
    const char **items = calloc((size_t)count, sizeof *items);
    if (!items) {
        note_error(p, "", "Not enough memory to build the account list.");
        p->worth_account = 0;
        return;
    }
    items[0] = "All accounts";
    for (int i = 0; i < p->account_count; i++) items[i + 1] = p->accounts[i].name;
    p->worth_account_items = items;
    p->worth_account_item_count = count;
    if (p->worth_account < 0 || p->worth_account >= count) p->worth_account = 0;
}

static void load_flow(dashboard_page *p) {
    char err[PAGE_ERR_CAP] = { 0 };
    if (p->flow_mode == FLOW_BY_MONTH) {
        if (transaction_service_daily_totals(p->db, p->flow_year, p->flow_month, &p->flow_days, &p->flow_day_count,
                                             err, sizeof err) == REPO_OK) {
            p->flow_ok = true;
        } else {
            note_error(p, err, "Income and expenses over time could not be loaded.");
        }
    } else {
        if (transaction_service_monthly_totals(p->db, &p->flow_months, &p->flow_month_count, err, sizeof err) ==
            REPO_OK) {
            p->flow_ok = true;
        } else {
            note_error(p, err, "Income and expenses over time could not be loaded.");
        }
    }
}

/* Range for the net worth chart: the whole selected month, or one week of
 * it. Week 1 is days 1-7, week 2 is days 8-14, and so on. */
static void load_worth(dashboard_page *p) {
    int days = date_days_in_month(p->worth_year, p->worth_month);
    if (days == 0) return;
    int weeks = (days + 6) / 7;
    if (p->worth_week < 1 || p->worth_week > weeks) p->worth_week = 1;

    int first_day = 1, last_day = days;
    if (p->worth_unit == WORTH_BY_WEEK) {
        first_day = (p->worth_week - 1) * 7 + 1;
        last_day = p->worth_week * 7;
        if (last_day > days) last_day = days;
        snprintf(p->worth_range_text, sizeof p->worth_range_text, "Week %d, %s %d", p->worth_week,
                 long_month_names[p->worth_month - 1], p->worth_year);
    } else {
        snprintf(p->worth_range_text, sizeof p->worth_range_text, "%s %d",
                 long_month_names[p->worth_month - 1], p->worth_year);
    }
    char from[11], to[11];
    date_make_text(p->worth_year, p->worth_month, first_day, from, sizeof from);
    date_make_text(p->worth_year, p->worth_month, last_day, to, sizeof to);

    int64_t account_id = 0;
    if (p->worth_account > 0 && p->worth_account <= p->account_count) {
        account_id = p->accounts[p->worth_account - 1].id;
    }
    char err[PAGE_ERR_CAP] = { 0 };
    if (transaction_service_net_worth_series(p->db, account_id, from, to, &p->worth_points, &p->worth_count, err,
                                             sizeof err) == REPO_OK) {
        p->worth_ok = true;
    } else {
        note_error(p, err, "Net worth over time could not be loaded.");
    }
}

static void reload(dashboard_page *p) {
    clear_data(p);
    p->notice[0] = '\0';
    p->range_text[0] = '\0';
    p->from[0] = '\0';
    p->to[0] = '\0';

    cui_date today = cui_date_today();
    if (p->period < DASH_THIS_MONTH || p->period > DASH_ALL_TIME ||
        !date_period_range((date_period_preset)p->period, today.year, today.month, p->from, sizeof p->from, p->to,
                           sizeof p->to)) {
        snprintf(p->notice, sizeof p->notice, "The selected period is not valid.");
        p->dirty = false;
        return;
    }
    if (p->period == DASH_ALL_TIME) {
        snprintf(p->range_text, sizeof p->range_text, "All dates");
    } else {
        char from_text[32], to_text[32];
        format_day(p->from, from_text, sizeof from_text);
        format_day(p->to, to_text, sizeof to_text);
        snprintf(p->range_text, sizeof p->range_text, "%s to %s", from_text, to_text);
    }

    char err[PAGE_ERR_CAP] = { 0 };

    /* Reference names for the recent list and the category bars. */
    if (account_service_list(p->db, &p->accounts, &p->account_count, err, sizeof err) != REPO_OK) {
        note_error(p, err, "The accounts could not be loaded.");
        err[0] = '\0';
    }
    if (category_service_list(p->db, &p->categories, &p->category_count, err, sizeof err) != REPO_OK) {
        note_error(p, err, "The categories could not be loaded.");
        err[0] = '\0';
    }

    /* The chart filters use the account list and the transaction years. */
    load_year_items(p, today, err, sizeof err);
    err[0] = '\0';
    load_worth_account_items(p);
    load_flow(p);
    load_worth(p);

    if (transaction_service_total_balance(p->db, &p->total_balance, err, sizeof err) == REPO_OK) {
        p->total_ok = true;
    } else {
        note_error(p, err, "The total balance could not be calculated.");
        err[0] = '\0';
    }

    if (transaction_service_period_totals(p->db, p->from, p->to, &p->income, &p->expense, &p->net, err, sizeof err) ==
        REPO_OK) {
        p->totals_ok = true;
    } else {
        note_error(p, err, "The period totals could not be calculated.");
        err[0] = '\0';
    }

    if (transaction_service_expense_by_category(p->db, p->from, p->to, &p->spending, &p->spending_count, err,
                                                sizeof err) == REPO_OK) {
        p->spending_ok = true;
    } else {
        note_error(p, err, "Spending by category could not be loaded.");
        err[0] = '\0';
    }

    if (transaction_service_list_recent(p->db, RECENT_LIMIT, &p->recent, &p->recent_count, err, sizeof err) ==
        REPO_OK) {
        p->recent_ok = true;
    } else {
        note_error(p, err, "Recent transactions could not be loaded.");
        err[0] = '\0';
    }

    p->dirty = false;
}

dashboard_page *dashboard_page_create(database *db, char *err, size_t err_cap) {
    dashboard_page *p = calloc(1, sizeof *p);
    if (!p) {
        if (err && err_cap > 0) snprintf(err, err_cap, "Not enough memory to open the dashboard page.");
        return NULL;
    }
    p->db = db;
    p->period = DASH_THIS_MONTH;
    cui_date today = cui_date_today();
    p->flow_mode = FLOW_ALL_TIME;
    p->flow_year = today.year;
    p->flow_month = today.month >= 1 && today.month <= 12 ? today.month : 1;
    p->worth_account = 0;
    p->worth_unit = WORTH_BY_MONTH;
    p->worth_year = today.year;
    p->worth_month = p->flow_month;
    p->worth_week = 1;
    p->dirty = true;
    return p;
}

void dashboard_page_destroy(dashboard_page *p) {
    if (!p) return;
    clear_data(p);
    free(p);
}

void dashboard_page_mark_dirty(dashboard_page *p) {
    if (p) p->dirty = true;
}

/* --- drawing ------------------------------------------------------------ */

static void draw_period_bar(cui_ctx *ui, dashboard_page *p) {
    static const char *period_items[] = { "This month", "Last month", "This year", "All time" };
    cui_row(ui, .width = CUI_FILL, .gap = 10, .align = CUI_ALIGN_CENTER, .wrap = true) {
        int before = p->period;
        cui_segmented(ui, "dash-period", period_items, 4, &p->period, .size = CUI_SIZE_SM);
        if (p->period != before) reload(p);
        if (p->period < DASH_THIS_MONTH || p->period > DASH_ALL_TIME) p->period = DASH_THIS_MONTH;
        cui_spacer(ui);
        char scope[128];
        snprintf(scope, sizeof scope, "All accounts \xc2\xb7 %s", p->range_text[0] ? p->range_text : "No period");
        cui_text(ui, scope, .size = 12, .color = CUI_COLOR_TEXT_MUTED, .nowrap = true);
    }
}

static void draw_metrics(cui_ctx *ui, dashboard_page *p, bool two_rows) {
    char total[MONEY_TEXT_MAX] = "\xe2\x80\x94";
    char income[MONEY_TEXT_MAX] = "\xe2\x80\x94";
    char expense[MONEY_TEXT_MAX] = "\xe2\x80\x94";
    char net[MONEY_TEXT_MAX] = "\xe2\x80\x94";
    if (p->total_ok) money_format(p->total_balance, false, total, sizeof total);
    if (p->totals_ok) {
        money_format(p->income, false, income, sizeof income);
        money_format(p->expense, false, expense, sizeof expense);
        money_format(p->net, true, net, sizeof net);
    }
    if (two_rows) {
        /* Four cards in one row get too narrow beside the sidebar; use 2 x 2. */
        cui_row(ui, .width = CUI_FILL, .gap = 12, .align = CUI_ALIGN_STRETCH) {
            cui_metric(ui, "Total balance", total, .icon = CUI_ICON_WALLET, .width = CUI_GROW(1));
            cui_metric(ui, "Income", income, .icon = CUI_ICON_TRENDING_UP, .width = CUI_GROW(1));
        }
        cui_row(ui, .width = CUI_FILL, .gap = 12, .align = CUI_ALIGN_STRETCH) {
            cui_metric(ui, "Expenses", expense, .icon = CUI_ICON_TRENDING_DOWN, .width = CUI_GROW(1));
            cui_metric(ui, "Net cash flow", net, .icon = CUI_ICON_CHART_BAR, .width = CUI_GROW(1));
        }
    } else {
        cui_row(ui, .width = CUI_FILL, .gap = 12, .align = CUI_ALIGN_STRETCH) {
            cui_metric(ui, "Total balance", total, .icon = CUI_ICON_WALLET, .width = CUI_GROW(1));
            cui_metric(ui, "Income", income, .icon = CUI_ICON_TRENDING_UP, .width = CUI_GROW(1));
            cui_metric(ui, "Expenses", expense, .icon = CUI_ICON_TRENDING_DOWN, .width = CUI_GROW(1));
            cui_metric(ui, "Net cash flow", net, .icon = CUI_ICON_CHART_BAR, .width = CUI_GROW(1));
        }
    }
}

static void draw_scope_note(cui_ctx *ui, dashboard_page *p) {
    char note[320];
    snprintf(note, sizeof note,
             "All amounts are in DZD. Total balance covers all accounts, including archived, and all dates. Income, "
             "expenses, net cash flow, and spending use %s and all accounts. The two charts have their own filters.",
             p->range_text[0] ? p->range_text : "the selected period");
    cui_text(ui, note, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
}

static void draw_spending_card(cui_ctx *ui, dashboard_page *p) {
    cui_card(ui, .width = CUI_GROW(1), .min_width = 280, .pad = 20, .gap = 12) {
        cui_column(ui, .width = CUI_FILL, .gap = 2) {
            cui_text(ui, "Spending by category", .font = CUI_FONT_MEDIUM, .size = 15);
            char sub[128];
            snprintf(sub, sizeof sub, "Expenses, all accounts \xc2\xb7 %s",
                     p->range_text[0] ? p->range_text : "selected period");
            cui_text(ui, sub, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
        }

        if (!p->spending_ok) {
            cui_text(ui, "Spending by category could not be loaded.", .color = CUI_COLOR_TEXT_MUTED);
        } else if (p->spending_count == 0) {
            cui_text(ui, "No expenses in this period.", .color = CUI_COLOR_TEXT_MUTED);
        } else {
            /* The period expense total comes from the same service totals as
             * the Expenses card, so the bars always match that figure. */
            for (int i = 0; i < p->spending_count; i++) {
                const category_spending *item = &p->spending[i];
                double share = 0.0;
                if (p->totals_ok && p->expense > 0) {
                    /* Display-only ratio; the amount itself stays exact integer money. */
                    share = (double)item->amount / (double)p->expense;
                }
                if (share < 0.0) share = 0.0;
                if (share > 1.0) share = 1.0;

                char amount[MONEY_TEXT_MAX];
                money_format(item->amount, false, amount, sizeof amount);
                char value[64];
                snprintf(value, sizeof value, "%s DZD", amount);

                cui_push_id_int(ui, (int)item->category_id);
                cui_column(ui, .width = CUI_FILL, .gap = 4) {
                    cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER) {
                        cui_text(ui, category_label(p, item->category_id), .size = 13, .width = CUI_FILL,
                                 .nowrap = true);
                        cui_text(ui, value, .font = CUI_FONT_MEDIUM, .size = 13, .tabular = true, .nowrap = true);
                    }
                    cui_progress(ui, (float)share, .height = 6, .tone = CUI_TONE_ACCENT);
                }
                cui_pop_id(ui);
            }
        }
    }
}

static void draw_recent_card(cui_ctx *ui, dashboard_page *p) {
    cui_card(ui, .width = CUI_GROW(1), .min_width = 280, .pad = 20, .gap = 12) {
        cui_column(ui, .width = CUI_FILL, .gap = 2) {
            cui_text(ui, "Recent transactions", .font = CUI_FONT_MEDIUM, .size = 15);
            char sub[96];
            snprintf(sub, sizeof sub, "Latest %d, newest first, across all dates", RECENT_LIMIT);
            cui_text(ui, sub, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
        }

        if (!p->recent_ok) {
            cui_text(ui, "Recent transactions could not be loaded.", .color = CUI_COLOR_TEXT_MUTED);
        } else if (p->recent_count == 0) {
            cui_text(ui, "No transactions yet.", .color = CUI_COLOR_TEXT_MUTED);
            cui_text(ui, "Add income or expenses on the Transactions page to see them here.", .size = 12,
                     .color = CUI_COLOR_TEXT_MUTED);
        } else {
            for (int i = 0; i < p->recent_count; i++) {
                const transaction *t = &p->recent[i];
                bool income = t->type == TRANSACTION_TYPE_INCOME;
                char amount[MONEY_TEXT_MAX];
                money_format(income ? t->amount : -t->amount, true, amount, sizeof amount);

                char meta[256];
                snprintf(meta, sizeof meta, "%s \xc2\xb7 %s \xc2\xb7 %s", t->date,
                         category_label(p, t->category_id), account_label(p, t->account_id));

                cui_column(ui, .width = CUI_FILL, .gap = 2) {
                    cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER) {
                        cui_text(ui, t->note[0] ? t->note : "No note", .size = 13, .width = CUI_FILL, .nowrap = true,
                                 .color = t->note[0] ? CUI_COLOR_FOREGROUND : CUI_COLOR_TEXT_MUTED);
                        cui_text(ui, amount, .font = CUI_FONT_MEDIUM, .size = 13, .tabular = true, .nowrap = true,
                                 .color = income ? CUI_COLOR_SUCCESS : CUI_COLOR_FOREGROUND);
                    }
                    cui_text(ui, meta, .size = 12, .color = CUI_COLOR_TEXT_MUTED, .nowrap = true);
                }
                if (i + 1 < p->recent_count) cui_separator(ui);
            }
        }
    }
}

/* --- charts ------------------------------------------------------------- */

static void draw_flow_controls(cui_ctx *ui, dashboard_page *p) {
    static const char *mode_items[] = { "All time", "By month" };
    bool changed = false;
    cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER, .wrap = true) {
        int old_mode = p->flow_mode;
        cui_segmented(ui, "dash-flow-mode", mode_items, 2, &p->flow_mode, .size = CUI_SIZE_SM);
        if (p->flow_mode != old_mode) changed = true;
        if (p->flow_mode == FLOW_BY_MONTH) {
            if (p->year_item_count > 0) {
                int year_idx = p->year_max - p->flow_year;
                if (year_idx < 0) year_idx = 0;
                if (year_idx >= p->year_item_count) year_idx = p->year_item_count - 1;
                if (cui_select(ui, "dash-flow-year", (const char *const *)p->year_items, p->year_item_count, &year_idx,
                               .width = CUI_PX(96))) {
                    p->flow_year = p->year_max - year_idx;
                    changed = true;
                }
            }
            int month_idx = p->flow_month - 1;
            if (month_idx < 0) month_idx = 0;
            if (month_idx > 11) month_idx = 11;
            if (cui_select(ui, "dash-flow-month", long_month_names, 12, &month_idx, .width = CUI_PX(130))) {
                p->flow_month = month_idx + 1;
                changed = true;
            }
        }
    }
    if (changed) reload(p);
}

static void draw_flow_chart(cui_ctx *ui, dashboard_page *p) {
    if (!p->flow_ok) {
        cui_text(ui, "Income and expenses over time could not be loaded.", .color = CUI_COLOR_TEXT_MUTED);
        return;
    }
    int count = p->flow_mode == FLOW_BY_MONTH ? p->flow_day_count : p->flow_month_count;
    if (count <= 0) {
        cui_text(ui, p->flow_mode == FLOW_BY_MONTH ? "No income or expenses in this month." : "No transactions yet.",
                 .color = CUI_COLOR_TEXT_MUTED);
        return;
    }

    float *income = malloc((size_t)count * sizeof *income);
    float *expense = malloc((size_t)count * sizeof *expense);
    const char **labels = malloc((size_t)count * sizeof *labels);
    char (*label_text)[16] = malloc((size_t)count * 16);
    if (!income || !expense || !labels || !label_text) {
        free(income);
        free(expense);
        free(labels);
        free(label_text);
        cui_text(ui, "Not enough memory to draw the chart.", .color = CUI_COLOR_TEXT_MUTED);
        return;
    }

    bool any = false;
    for (int i = 0; i < count; i++) {
        int64_t in = 0, out = 0;
        if (p->flow_mode == FLOW_BY_MONTH) {
            in = p->flow_days[i].income;
            out = p->flow_days[i].expense;
            snprintf(label_text[i], 16, "%d %s", iso_day(p->flow_days[i].date),
                     short_month_names[iso_month(p->flow_days[i].date) - 1]);
        } else {
            in = p->flow_months[i].income;
            out = p->flow_months[i].expense;
            snprintf(label_text[i], 16, "%s %d", short_month_names[p->flow_months[i].month - 1],
                     p->flow_months[i].year);
        }
        /* Chart values are display floats; the totals above stay exact integers. */
        income[i] = (float)in;
        expense[i] = (float)out;
        if (in != 0 || out != 0) any = true;
        labels[i] = label_text[i];
    }

    if (!any) {
        cui_text(ui, p->flow_mode == FLOW_BY_MONTH ? "No income or expenses in this month." : "No transactions yet.",
                 .color = CUI_COLOR_TEXT_MUTED);
    } else {
        cui_series series[2] = {
            { "Income", income, count, CUI_COLOR_SUCCESS },
            { "Expenses", expense, count, CUI_COLOR_DANGER },
        };
        cui_line_chart(ui, "dash-flow-chart", series, 2, .labels = (const char *const *)labels, .label_count = count,
                       .height = 240, .format = "%.0f");
    }
    free(income);
    free(expense);
    free(labels);
    free(label_text);
}

static void draw_flow_card(cui_ctx *ui, dashboard_page *p) {
    cui_card(ui, .width = CUI_FILL, .min_width = 280, .pad = 20, .gap = 12) {
        cui_column(ui, .width = CUI_FILL, .gap = 2) {
            cui_text(ui, "Income and expenses over time", .font = CUI_FONT_MEDIUM, .size = 15);
            char sub[160];
            if (p->flow_mode == FLOW_BY_MONTH) {
                snprintf(sub, sizeof sub, "Daily totals \xc2\xb7 %s %d \xc2\xb7 all accounts \xc2\xb7 DZD",
                         long_month_names[p->flow_month - 1], p->flow_year);
            } else {
                snprintf(sub, sizeof sub, "Monthly totals for months with activity \xc2\xb7 all accounts \xc2\xb7 DZD");
            }
            cui_text(ui, sub, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
        }
        draw_flow_controls(ui, p);
        draw_flow_chart(ui, p);
    }
}

static void draw_worth_controls(cui_ctx *ui, dashboard_page *p) {
    static const char *unit_items[] = { "By month", "By week" };
    static const char *week_items[] = { "Week 1", "Week 2", "Week 3", "Week 4", "Week 5" };
    bool changed = false;
    cui_row(ui, .width = CUI_FILL, .gap = 8, .align = CUI_ALIGN_CENTER, .wrap = true) {
        if (p->worth_account_item_count > 0) {
            int account_idx = p->worth_account;
            if (cui_select(ui, "dash-worth-account", (const char *const *)p->worth_account_items,
                           p->worth_account_item_count, &account_idx, .width = CUI_PX(180))) {
                p->worth_account = account_idx;
                changed = true;
            }
        }
        int old_unit = p->worth_unit;
        cui_segmented(ui, "dash-worth-unit", unit_items, 2, &p->worth_unit, .size = CUI_SIZE_SM);
        if (p->worth_unit != old_unit) changed = true;

        if (p->year_item_count > 0) {
            int year_idx = p->year_max - p->worth_year;
            if (year_idx < 0) year_idx = 0;
            if (year_idx >= p->year_item_count) year_idx = p->year_item_count - 1;
            if (cui_select(ui, "dash-worth-year", (const char *const *)p->year_items, p->year_item_count, &year_idx,
                           .width = CUI_PX(96))) {
                p->worth_year = p->year_max - year_idx;
                changed = true;
            }
        }
        int month_idx = p->worth_month - 1;
        if (month_idx < 0) month_idx = 0;
        if (month_idx > 11) month_idx = 11;
        if (cui_select(ui, "dash-worth-month", long_month_names, 12, &month_idx, .width = CUI_PX(130))) {
            p->worth_month = month_idx + 1;
            p->worth_week = 1;
            changed = true;
        }
        if (p->worth_unit == WORTH_BY_WEEK) {
            int days = date_days_in_month(p->worth_year, p->worth_month);
            int weeks = (days + 6) / 7;
            if (weeks < 1) weeks = 1;
            if (weeks > 5) weeks = 5;
            int week_idx = p->worth_week - 1;
            if (week_idx < 0) week_idx = 0;
            if (week_idx >= weeks) week_idx = weeks - 1;
            if (cui_select(ui, "dash-worth-week", week_items, weeks, &week_idx, .width = CUI_PX(110))) {
                p->worth_week = week_idx + 1;
                changed = true;
            }
        }
    }
    if (changed) reload(p);
}

static void draw_worth_chart(cui_ctx *ui, dashboard_page *p) {
    if (!p->worth_ok) {
        cui_text(ui, "Net worth over time could not be loaded.", .color = CUI_COLOR_TEXT_MUTED);
        return;
    }
    if (p->worth_account == 0 && p->account_count == 0) {
        cui_text(ui, "No accounts yet. Add an account to see its net worth over time.",
                 .color = CUI_COLOR_TEXT_MUTED);
        return;
    }
    int count = p->worth_count;
    if (count <= 0) {
        cui_text(ui, "No data for this period.", .color = CUI_COLOR_TEXT_MUTED);
        return;
    }

    float *values = malloc((size_t)count * sizeof *values);
    const char **labels = malloc((size_t)count * sizeof *labels);
    char (*label_text)[16] = malloc((size_t)count * 16);
    if (!values || !labels || !label_text) {
        free(values);
        free(labels);
        free(label_text);
        cui_text(ui, "Not enough memory to draw the chart.", .color = CUI_COLOR_TEXT_MUTED);
        return;
    }
    int64_t lowest = p->worth_points[0].balance, highest = p->worth_points[0].balance;
    for (int i = 0; i < count; i++) {
        /* Chart values are display floats; stored balances stay exact integers. */
        values[i] = (float)p->worth_points[i].balance;
        if (p->worth_points[i].balance < lowest) lowest = p->worth_points[i].balance;
        if (p->worth_points[i].balance > highest) highest = p->worth_points[i].balance;
        snprintf(label_text[i], 16, "%d %s", iso_day(p->worth_points[i].date),
                 short_month_names[iso_month(p->worth_points[i].date) - 1]);
        labels[i] = label_text[i];
    }

    /* A flat or almost flat series gets a readable range around its value;
     * otherwise the integer axis labels would all round to the same number. */
    float axis_min = 0.0f, axis_max = 0.0f;
    bool fixed_range = false;
    {
        double lo = (double)lowest, hi = (double)highest;
        double mid = (lo + hi) / 2.0;
        double wanted = mid < 0 ? -mid * 0.2 : mid * 0.2;
        if (wanted < 200.0) wanted = 200.0;
        if (hi - lo < wanted) {
            lo = mid - wanted / 2.0;
            hi = mid + wanted / 2.0;
            if (lowest >= 0 && lo < 0) {
                lo = 0.0;
                hi = wanted;
            } else if (highest <= 0 && hi > 0) {
                hi = 0.0;
                lo = -wanted;
            }
            axis_min = (float)lo;
            axis_max = (float)hi;
            fixed_range = axis_min != axis_max;
        }
    }

    cui_series series[1] = {
        { "Net worth", values, count, CUI_COLOR_SERIES(0) },
    };
    if (fixed_range) {
        cui_line_chart(ui, "dash-worth-chart", series, 1, .labels = (const char *const *)labels, .label_count = count,
                       .height = 240, .area = true, .format = "%.0f", .min = axis_min, .max = axis_max);
    } else {
        cui_line_chart(ui, "dash-worth-chart", series, 1, .labels = (const char *const *)labels, .label_count = count,
                       .height = 240, .area = true, .format = "%.0f");
    }
    free(values);
    free(labels);
    free(label_text);
}

static void draw_worth_card(cui_ctx *ui, dashboard_page *p) {
    cui_card(ui, .width = CUI_FILL, .min_width = 280, .pad = 20, .gap = 12) {
        cui_column(ui, .width = CUI_FILL, .gap = 2) {
            cui_text(ui, "Net worth over time", .font = CUI_FONT_MEDIUM, .size = 15);
            const char *who = "All accounts";
            if (p->worth_account > 0 && p->worth_account <= p->account_count) {
                who = p->accounts[p->worth_account - 1].name;
            }
            char sub[224];
            snprintf(sub, sizeof sub, "Balance at the end of each day \xc2\xb7 %s \xc2\xb7 %s \xc2\xb7 DZD", who,
                     p->worth_range_text[0] ? p->worth_range_text : "No period");
            cui_text(ui, sub, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
        }
        draw_worth_controls(ui, p);
        draw_worth_chart(ui, p);
    }
}

static void draw_lower(cui_ctx *ui, dashboard_page *p) {
    cui_row(ui, .width = CUI_FILL, .gap = 12, .wrap = true, .align = CUI_ALIGN_START) {
        draw_spending_card(ui, p);
        draw_recent_card(ui, p);
    }
}

void dashboard_page_draw(cui_ctx *ui, dashboard_page *p, bool narrow) {
    if (p->dirty) reload(p);

    float pad = narrow ? 16.0f : 32.0f;
    bool two_rows = cui_viewport_size(ui).x < 1000;
    cui_scroll(ui, .id = "dash-scroll", .width = CUI_FILL, .height = CUI_FILL, .pad = pad, .gap = 14,
               .fade_edges = true) {
        if (p->notice[0]) cui_alert(ui, p->notice, .tone = CUI_TONE_DANGER);
        draw_period_bar(ui, p);
        draw_metrics(ui, p, two_rows);
        draw_scope_note(ui, p);
        draw_lower(ui, p);
        draw_worth_card(ui, p);
        draw_flow_card(ui, p);
    }
}
