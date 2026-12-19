#include <cui/cui.h>
#include <cui/cui_app.h>

#include "database/database.h"
#include "ui/accounts_page.h"
#include "ui/budgets_page.h"
#include "ui/categories_page.h"
#include "ui/dashboard_page.h"
#include "ui/analytics_page.h"
#include "ui/goals_page.h"
#include "ui/settings_page.h"
#include "ui/transactions_page.h"

#include <stdio.h>

/* Pages of the main navigation. */
typedef enum app_page {
    PAGE_DASHBOARD = 0,
    PAGE_TRANSACTIONS,
    PAGE_ACCOUNTS,
    PAGE_CATEGORIES,
    PAGE_BUDGETS,
    PAGE_ANALYTICS,
    PAGE_GOALS,
    PAGE_SETTINGS,
    PAGE_COUNT
} app_page;

/* Navigation state only. Persistent financial data will live in its own
 * modules and must never be stored here. */
typedef struct app_state {
    app_page page;
    bool drawer_open;   /* narrow-window menu sheet */
    char db_error[1024]; /* non-empty when the database could not be opened */
    tx_page *tx_page;    /* transactions page state while the database is open */
    accounts_page *accounts_page;
    categories_page *categories_page;
    budgets_page *budgets_page;
    dashboard_page *dashboard_page;
    analytics_page *analytics_page;
    goals_page *goals_page;
    settings_page *settings_page;
    char db_path[1024];
} app_state;

static const struct {
    const char *name;
    const char *icon;
    const char *summary;
} pages[PAGE_COUNT] = {
    { "Dashboard", CUI_ICON_LAYOUT_DASHBOARD, "Balances, income, expenses, and recent activity." },
    { "Transactions", CUI_ICON_LIST, "Record and review income and expenses." },
    { "Accounts", CUI_ICON_WALLET, "Cash, bank, and savings accounts." },
    { "Categories", CUI_ICON_TAG, "Groups for income and expenses." },
    { "Budgets", CUI_ICON_TARGET, "Spending limits for a period." },
    { "Analytics", CUI_ICON_CHART_BAR, "Spending trends and comparisons." },
    { "Goals", CUI_ICON_TARGET, "Track savings goals and progress." },
    { "Settings", CUI_ICON_SETTINGS, "Currency, date format, and other preferences." },
};

static bool is_narrow(cui_ctx *ui) {
    return cui_viewport_size(ui).x < 760;
}

static void brand(cui_ctx *ui) {
    static cui_texture logo_tex = 0;
    static int logo_w = 0, logo_h = 0;
    static bool logo_tried = false;
    if (!logo_tried) {
        const char *paths[] = { "src/assets/logo.png", "assets/logo.png", "logo.png" };
        logo_tried = true;
        for (int i = 0; i < 3 && !logo_tex; i++) {
            logo_tex = cui_image_load(ui, paths[i], &logo_w, &logo_h);
        }
    }
    cui_row(ui, .gap = 10, .pad_x = 8, .pad_top = 6, .pad_bottom = 16, .align = CUI_ALIGN_CENTER) {
        if (logo_tex) {
            cui_image_ex(ui, logo_tex, &(cui_image_opts){ .width = 28, .height = 28 });
        } else {
            cui_box(ui, .width = CUI_PX(28), .height = CUI_PX(28), .radius = 8, .bg = CUI_COLOR_ACCENT, .dir = CUI_STACK,
                    .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER) {
                cui_text(ui, "N", .font = CUI_FONT_DISPLAY, .size = 15, .color = CUI_COLOR_ACCENT_FOREGROUND);
            }
        }
        cui_text(ui, "Nummus", .font = CUI_FONT_MEDIUM, .size = 16, .nowrap = true);
    }
}

static void nav_items(cui_ctx *ui, app_state *s) {
    cui_nav_section(ui, "Menu");
    for (int i = 0; i < PAGE_COUNT; i++) {
        if (cui_nav_item(ui, pages[i].name, .icon = pages[i].icon, .selected = s->page == (app_page)i, .group = "nav")) {
            s->page = (app_page)i;
            s->drawer_open = false;
            /* Other pages may change accounts or categories; refresh on return. */
            if (s->page == PAGE_TRANSACTIONS) tx_page_mark_dirty(s->tx_page);
            /* Transactions change balances; accounts reload when shown again. */
            if (s->page == PAGE_ACCOUNTS) accounts_page_mark_dirty(s->accounts_page);
            if (s->page == PAGE_CATEGORIES) categories_page_mark_dirty(s->categories_page);
            if (s->page == PAGE_BUDGETS) budgets_page_mark_dirty(s->budgets_page);
            /* Figures depend on transactions, accounts, and categories. */
            if (s->page == PAGE_DASHBOARD) dashboard_page_mark_dirty(s->dashboard_page);
            if (s->page == PAGE_ANALYTICS) analytics_page_mark_dirty(s->analytics_page);
            if (s->page == PAGE_GOALS) goals_page_mark_dirty(s->goals_page);
            if (s->page == PAGE_SETTINGS) settings_page_mark_dirty(s->settings_page);
        }
    }
}

static void sidebar(cui_ctx *ui, app_state *s) {
    cui_column(ui, .width = CUI_PX(232), .height = CUI_FILL, .bg = CUI_COLOR_SURFACE_MUTED, .pad = 12, .gap = 2) {
        brand(ui);
        nav_items(ui, s);
    }
}

static void topbar(cui_ctx *ui, app_state *s, bool narrow) {
    cui_row(ui, .width = CUI_FILL, .gap = 10, .pad_x = narrow ? 12.0f : 32.0f, .pad_y = 14, .align = CUI_ALIGN_CENTER) {
        if (narrow && cui_icon_button(ui, CUI_ICON_MENU, .tooltip = "Menu")) s->drawer_open = true;
        cui_heading(ui, pages[s->page].name, 3);
    }
}

/* Placeholder content: enough to verify that navigation selects the right page. */
static void page_content(cui_ctx *ui, app_state *s) {
    if (s->db_error[0]) {
        cui_box(ui, .width = CUI_FILL, .bg = CUI_COLOR_SURFACE, .border = 1, .border_color = CUI_COLOR_DANGER, .radius = 12,
                .pad = 24, .gap = 8) {
            cui_text(ui, "Database error", .font = CUI_FONT_MEDIUM, .size = 16, .color = CUI_COLOR_DANGER);
            cui_text(ui, "Nummus could not open its local database. No data was changed.", .color = CUI_COLOR_TEXT_SECONDARY);
            cui_text(ui, s->db_error, .color = CUI_COLOR_TEXT_MUTED);
        }
        return;
    }
    cui_box(ui, .width = CUI_FILL, .bg = CUI_COLOR_SURFACE, .border = 1, .radius = 12, .pad = 24, .gap = 8) {
        cui_text(ui, pages[s->page].name, .font = CUI_FONT_MEDIUM, .size = 16);
        cui_text(ui, pages[s->page].summary, .color = CUI_COLOR_TEXT_SECONDARY);
        cui_text(ui, "This page is a placeholder. Its features come in a later task.", .color = CUI_COLOR_TEXT_MUTED);
    }
}

static void frame(cui_ctx *ui, void *user) {
    app_state *s = user;
    bool narrow = is_narrow(ui);
    if (!narrow) s->drawer_open = false;

    cui_row(ui, .width = CUI_FILL, .height = CUI_FILL, .align = CUI_ALIGN_STRETCH, .bg = CUI_COLOR_BACKGROUND) {
        if (!narrow) {
            sidebar(ui, s);
            cui_separator(ui);
        }
        cui_column(ui, .width = CUI_FILL, .height = CUI_FILL) {
            topbar(ui, s, narrow);
            cui_separator(ui);
            /* The transactions page owns its scrolling, so it fills the area below the top bar. */
            if (!s->db_error[0] && s->page == PAGE_TRANSACTIONS && s->tx_page) {
                tx_page_draw(ui, s->tx_page, narrow);
            } else if (!s->db_error[0] && s->page == PAGE_ACCOUNTS && s->accounts_page) {
                accounts_page_draw(ui, s->accounts_page, narrow);
            } else if (!s->db_error[0] && s->page == PAGE_CATEGORIES && s->categories_page) {
                categories_page_draw(ui, s->categories_page, narrow);
            } else if (!s->db_error[0] && s->page == PAGE_BUDGETS && s->budgets_page) {
                budgets_page_draw(ui, s->budgets_page, narrow);
            } else if (!s->db_error[0] && s->page == PAGE_DASHBOARD && s->dashboard_page) {
                dashboard_page_draw(ui, s->dashboard_page, narrow);
            } else if (!s->db_error[0] && s->page == PAGE_ANALYTICS && s->analytics_page) {
                analytics_page_draw(ui, s->analytics_page, narrow);
            } else if (!s->db_error[0] && s->page == PAGE_GOALS && s->goals_page) {
                goals_page_draw(ui, s->goals_page, narrow);
            } else if (!s->db_error[0] && s->page == PAGE_SETTINGS && s->settings_page) {
                settings_page_draw(ui, s->settings_page, narrow);
            } else {
                cui_scroll(ui, .id = "content", .pad = narrow ? 16.0f : 32.0f, .gap = 16, .fade_edges = true) {
                    page_content(ui, s);
                }
            }
        }
    }

    cui_sheet(ui, "Nummus", &s->drawer_open, .side = CUI_SIDE_LEFT, .size = 280) { nav_items(ui, s); }
}

int main(void) {
    app_state state = { .page = PAGE_DASHBOARD, .drawer_open = false };

    /* Open the local database before the window appears. A failure is shown
     * in the UI and the app still starts and closes cleanly. */
    database *db = NULL;
    char db_err[1024] = { 0 };
    db_status db_result = DB_ERR_PATH;
    if (db_default_path(state.db_path, sizeof state.db_path, db_err, sizeof db_err)) {
        db_result = db_open(state.db_path, &db, db_err, sizeof db_err);
    }
    if (db_result != DB_OK) {
        snprintf(state.db_error, sizeof state.db_error, "%s", db_err[0] ? db_err : "Unknown database error.");
    } else {
        state.tx_page = tx_page_create(db, db_err, sizeof db_err);
        if (state.tx_page) state.accounts_page = accounts_page_create(db, db_err, sizeof db_err);
        if (state.accounts_page) state.categories_page = categories_page_create(db, db_err, sizeof db_err);
        if (state.categories_page) state.budgets_page = budgets_page_create(db, db_err, sizeof db_err);
        if (state.budgets_page) state.dashboard_page = dashboard_page_create(db, db_err, sizeof db_err);
        if (state.dashboard_page) state.analytics_page = analytics_page_create(db, db_err, sizeof db_err);
        if (state.analytics_page) state.goals_page = goals_page_create(db, db_err, sizeof db_err);
        if (state.goals_page) state.settings_page = settings_page_create(db, state.db_path, db_err, sizeof db_err);
        if (!state.tx_page || !state.accounts_page || !state.categories_page || !state.budgets_page || !state.dashboard_page || !state.analytics_page || !state.goals_page || !state.settings_page) {
            /* Without the page state the pages fall back to the placeholder. */
            snprintf(state.db_error, sizeof state.db_error, "%s", db_err[0] ? db_err : "Unknown error.");
        }
    }

    int exit_code = cui_app_run(&(cui_app_desc){
                                    .title = "Nummus",
                                    .width = 1080,
                                    .height = 720,
                                    .theme = CUI_THEME_DARK,
                                    .accent = CUI_ACCENT_AMBER,
                                },
                                frame, &state);
    tx_page_destroy(state.tx_page);
    accounts_page_destroy(state.accounts_page);
    categories_page_destroy(state.categories_page);
    budgets_page_destroy(state.budgets_page);
    dashboard_page_destroy(state.dashboard_page);
    analytics_page_destroy(state.analytics_page);
    goals_page_destroy(state.goals_page);
    settings_page_destroy(state.settings_page);
    db_close(db);
    return exit_code;
}
