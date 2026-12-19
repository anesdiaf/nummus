#include "ui/transactions_page.h"

#include "core/date.h"
#include "core/money.h"
#include "repositories/account_repository.h"
#include "repositories/category_repository.h"
#include "repositories/transaction_repository.h"
#include "services/transaction_service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE_ERR_CAP 256
#define SEARCH_MAX 64
#define AMOUNT_TEXT_MAX 32

struct tx_page {
    database *db;

    /* Cached reference lists. Accounts and categories are small tables and
     * change only on their own pages, so they are loaded with the page. */
    account *accounts;
    int account_count;
    const char **account_names;        /* account_count pointers */
    const char **account_filter_names; /* 1 + account_count, "All accounts" first */
    const char **form_account_names;   /* active accounts; plus the current archived one while editing */
    int64_t *form_account_ids;         /* ids matching form_account_names */
    int form_account_count;
    int form_account_base;             /* number of active accounts at the front */

    category *categories;
    int category_count;
    const char **category_filter_names; /* 1 + category_count, "All categories" first */
    const char **form_category_names;   /* "No category" + active categories of the form type */
    int64_t *form_category_ids;         /* ids matching names[1..] */
    int form_category_count;

    transaction *txs;
    int tx_count;
    bool dirty;

    /* Filters. filter_account and filter_category are 0 for "all". */
    char search[SEARCH_MAX];
    int filter_type;     /* 0 all, 1 income, 2 expense */
    int filter_account;
    int filter_category;

    /* Create/edit dialog. form_type uses transaction_type values. */
    bool form_open;
    bool form_editing;
    bool form_tried;
    int64_t form_id;
    int form_type;
    char form_amount[AMOUNT_TEXT_MAX];
    int form_account;
    int form_category;
    cui_date form_date;
    char form_note[TRANSACTION_NOTE_MAX];
    char form_error[PAGE_ERR_CAP];

    /* Delete confirmation dialog. */
    bool delete_open;
    int64_t delete_id;
    char delete_summary[320];
    char delete_error[PAGE_ERR_CAP];

    /* List-level problem, such as a failed load. */
    char notice[PAGE_ERR_CAP];
};

/* --- small helpers ------------------------------------------------------ */

static bool contains_nocase(const char *haystack, const char *needle) {
    if (!needle[0]) return true;
    for (const char *h = haystack; *h; h++) {
        const char *a = h, *b = needle;
        while (*a && *b) {
            char ca = *a, cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
            if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
            if (ca != cb) break;
            a++;
            b++;
        }
        if (!*b) return true;
    }
    return false;
}

static const char *account_name(const tx_page *p, int64_t id) {
    for (int i = 0; i < p->account_count; i++) {
        if (p->accounts[i].id == id) return p->accounts[i].name;
    }
    return "Unknown account";
}

static const char *category_name(const tx_page *p, int64_t id) {
    if (id == TRANSACTION_NO_CATEGORY) return "None";
    for (int i = 0; i < p->category_count; i++) {
        if (p->categories[i].id == id) return p->categories[i].name;
    }
    return "Unknown category";
}

static int find_account_index(const tx_page *p, int64_t id) {
    for (int i = 0; i < p->account_count; i++) {
        if (p->accounts[i].id == id) return i;
    }
    return -1;
}

static cui_date iso_to_date(const char *iso) {
    cui_date d = { 0, 0, 0 };
    if (date_text_is_valid(iso)) {
        d.year = (iso[0] - '0') * 1000 + (iso[1] - '0') * 100 + (iso[2] - '0') * 10 + (iso[3] - '0');
        d.month = (iso[5] - '0') * 10 + (iso[6] - '0');
        d.day = (iso[8] - '0') * 10 + (iso[9] - '0');
    }
    if (d.year < 1) d = cui_date_today();
    return d;
}

/* --- loading ------------------------------------------------------------ */

static void clear_reference(tx_page *p) {
    account_list_free(p->accounts);
    free(p->account_names);
    free(p->account_filter_names);
    free(p->form_account_names);
    free(p->form_account_ids);
    category_list_free(p->categories);
    free(p->category_filter_names);
    free(p->form_category_names);
    free(p->form_category_ids);
    p->accounts = NULL;
    p->account_count = 0;
    p->account_names = p->account_filter_names = NULL;
    p->form_account_names = NULL;
    p->form_account_ids = NULL;
    p->form_account_count = 0;
    p->form_account_base = 0;
    p->categories = NULL;
    p->category_count = 0;
    p->category_filter_names = NULL;
    p->form_category_names = NULL;
    p->form_category_ids = NULL;
    p->form_category_count = 0;
}

static void reload_reference(tx_page *p) {
    char err[PAGE_ERR_CAP] = { 0 };
    account *accounts = NULL;
    int account_count = 0;
    category *categories = NULL;
    int category_count = 0;

    if (account_list(p->db, &accounts, &account_count, err, sizeof err) != REPO_OK ||
        category_list(p->db, &categories, &category_count, err, sizeof err) != REPO_OK) {
        account_list_free(accounts);
        category_list_free(categories);
        snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "Accounts and categories could not be loaded.");
        return;
    }

    const char **account_names = calloc((size_t)account_count + 1, sizeof *account_names);
    const char **account_filter_names = calloc((size_t)account_count + 1, sizeof *account_filter_names);
    const char **form_account_names = calloc((size_t)account_count + 1, sizeof *form_account_names);
    int64_t *form_account_ids = calloc((size_t)account_count + 1, sizeof *form_account_ids);
    const char **category_filter_names = calloc((size_t)category_count + 1, sizeof *category_filter_names);
    const char **form_category_names = calloc((size_t)category_count + 1, sizeof *form_category_names);
    int64_t *form_category_ids = calloc((size_t)category_count + 1, sizeof *form_category_ids);
    if (!account_names || !account_filter_names || !form_account_names || !form_account_ids || !category_filter_names ||
        !form_category_names || !form_category_ids) {
        free(account_names);
        free(account_filter_names);
        free(form_account_names);
        free(form_account_ids);
        free(category_filter_names);
        free(form_category_names);
        free(form_category_ids);
        account_list_free(accounts);
        category_list_free(categories);
        snprintf(p->notice, sizeof p->notice, "Not enough memory to load the transactions page.");
        return;
    }

    int active_accounts = 0;
    for (int i = 0; i < account_count; i++) {
        account_names[i] = accounts[i].name;
        account_filter_names[i + 1] = accounts[i].name;
        /* Archived accounts stay in the filter so old activity is visible,
         * but they are not offered for new transactions. */
        if (!accounts[i].archived) {
            form_account_ids[active_accounts] = accounts[i].id;
            form_account_names[active_accounts] = accounts[i].name;
            active_accounts++;
        }
    }
    account_filter_names[0] = "All accounts";
    for (int i = 0; i < category_count; i++) {
        category_filter_names[i + 1] = categories[i].name;
    }
    category_filter_names[0] = "All categories";
    form_category_names[0] = "No category";

    clear_reference(p);
    p->accounts = accounts;
    p->account_count = account_count;
    p->account_names = account_names;
    p->account_filter_names = account_filter_names;
    p->form_account_names = form_account_names;
    p->form_account_ids = form_account_ids;
    p->form_account_count = active_accounts;
    p->form_account_base = active_accounts;
    p->categories = categories;
    p->category_count = category_count;
    p->category_filter_names = category_filter_names;
    p->form_category_names = form_category_names;
    p->form_category_ids = form_category_ids;
    p->form_category_count = 1;

    if (p->filter_account > p->account_count) p->filter_account = 0;
    if (p->filter_category > p->category_count) p->filter_category = 0;
}

static void reload_transactions(tx_page *p) {
    transaction *txs = NULL;
    int count = 0;
    char err[PAGE_ERR_CAP] = { 0 };
    if (transaction_service_list(p->db, &txs, &count, err, sizeof err) != REPO_OK) {
        snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "The transactions could not be loaded.");
        return;
    }
    transaction_list_free(p->txs);
    p->txs = txs;
    p->tx_count = count;
}

tx_page *tx_page_create(database *db, char *err, size_t err_cap) {
    tx_page *p = calloc(1, sizeof *p);
    if (!p) {
        if (err && err_cap > 0) snprintf(err, err_cap, "Not enough memory to open the transactions page.");
        return NULL;
    }
    p->db = db;
    p->form_account = -1;
    p->dirty = true;
    return p;
}

void tx_page_destroy(tx_page *p) {
    if (!p) return;
    clear_reference(p);
    transaction_list_free(p->txs);
    free(p);
}

void tx_page_mark_dirty(tx_page *p) {
    if (p) p->dirty = true;
}

static void reload_if_dirty(tx_page *p) {
    if (!p->dirty) return;
    p->notice[0] = '\0';
    reload_reference(p);
    reload_transactions(p);
    p->dirty = false;
}

/* --- form state --------------------------------------------------------- */

/* Rebuilds the category choices of the form for its current type. Index 0 is
 * always "No category". Archived categories are hidden, except keep_id when
 * an existing transaction still uses one. */
static void build_form_categories(tx_page *p, int64_t keep_id) {
    category_kind want = p->form_type == (int)TRANSACTION_TYPE_INCOME ? CATEGORY_KIND_INCOME : CATEGORY_KIND_EXPENSE;
    int count = 1;
    p->form_category_names[0] = "No category";
    p->form_category = 0;
    for (int i = 0; i < p->category_count; i++) {
        const category *c = &p->categories[i];
        if (c->kind != want) continue;
        if (c->archived && c->id != keep_id) continue;
        p->form_category_ids[count - 1] = c->id;
        p->form_category_names[count] = c->name;
        if (c->id == keep_id) p->form_category = count;
        count++;
    }
    p->form_category_count = count;
}

static void open_new_form(tx_page *p) {
    p->form_editing = false;
    p->form_tried = false;
    p->form_id = 0;
    p->form_type = (int)TRANSACTION_TYPE_EXPENSE;
    p->form_amount[0] = '\0';
    p->form_account_count = p->form_account_base;
    p->form_account = p->form_account_count > 0 ? 0 : -1;
    if (p->filter_account > 0 && p->filter_account <= p->account_count) {
        int64_t wanted = p->accounts[p->filter_account - 1].id;
        for (int i = 0; i < p->form_account_count; i++) {
            if (p->form_account_ids[i] == wanted) {
                p->form_account = i;
                break;
            }
        }
    }
    p->form_date = cui_date_today();
    p->form_note[0] = '\0';
    p->form_error[0] = '\0';
    build_form_categories(p, TRANSACTION_NO_CATEGORY);
    p->form_open = true;
}

static void open_edit_form(tx_page *p, const transaction *t) {
    p->form_editing = true;
    p->form_tried = false;
    p->form_id = t->id;
    p->form_type = (int)t->type;
    snprintf(p->form_amount, sizeof p->form_amount, "%lld", (long long)t->amount);

    /* The current account may be archived. Keep it selectable for this
     * transaction so editing other fields does not change the account. */
    p->form_account_count = p->form_account_base;
    p->form_account = -1;
    for (int i = 0; i < p->form_account_count; i++) {
        if (p->form_account_ids[i] == t->account_id) {
            p->form_account = i;
            break;
        }
    }
    if (p->form_account < 0) {
        int ai = find_account_index(p, t->account_id);
        if (ai >= 0 && p->form_account_count <= p->account_count) {
            p->form_account = p->form_account_count;
            p->form_account_ids[p->form_account] = p->accounts[ai].id;
            p->form_account_names[p->form_account] = p->accounts[ai].name;
            p->form_account_count++;
        }
    }

    build_form_categories(p, t->category_id);
    p->form_date = iso_to_date(t->date);
    snprintf(p->form_note, sizeof p->form_note, "%s", t->note);
    p->form_error[0] = '\0';
    p->form_open = true;
}

static void open_delete(tx_page *p, const transaction *t) {
    char amount[40];
    money_format(t->amount, false, amount, sizeof amount);
    snprintf(p->delete_summary, sizeof p->delete_summary, "%s of %s DZD on %s (%s) from %s.",
             t->type == TRANSACTION_TYPE_INCOME ? "Income" : "Expense", amount, t->date,
             category_name(p, t->category_id), account_name(p, t->account_id));
    p->delete_id = t->id;
    p->delete_error[0] = '\0';
    p->delete_open = true;
}

static void save_form(cui_ctx *ui, tx_page *p) {
    p->form_tried = true;
    p->form_error[0] = '\0';

    int64_t amount = 0;
    if (!money_parse_amount(p->form_amount, &amount)) {
        snprintf(p->form_error, sizeof p->form_error, "Enter the amount as a whole number with digits only.");
        return;
    }
    if (p->form_account < 0 || p->form_account >= p->form_account_count) {
        snprintf(p->form_error, sizeof p->form_error, "Choose an account.");
        return;
    }
    if (p->form_date.year < 1) {
        snprintf(p->form_error, sizeof p->form_error, "Choose a date.");
        return;
    }

    transaction t;
    memset(&t, 0, sizeof t);
    t.id = p->form_id;
    t.type = p->form_type == (int)TRANSACTION_TYPE_INCOME ? TRANSACTION_TYPE_INCOME : TRANSACTION_TYPE_EXPENSE;
    t.amount = amount;
    t.account_id = p->form_account_ids[p->form_account];
    t.category_id = (p->form_category > 0 && p->form_category < p->form_category_count)
                        ? p->form_category_ids[p->form_category - 1]
                        : TRANSACTION_NO_CATEGORY;
    snprintf(t.date, sizeof t.date, "%04d-%02d-%02d", p->form_date.year, p->form_date.month, p->form_date.day);
    snprintf(t.note, sizeof t.note, "%s", p->form_note);

    char err[PAGE_ERR_CAP] = { 0 };
    int64_t new_id = 0;
    repo_status st = p->form_editing ? transaction_service_update(p->db, &t, err, sizeof err)
                                     : transaction_service_create(p->db, &t, &new_id, err, sizeof err);
    if (st != REPO_OK) {
        snprintf(p->form_error, sizeof p->form_error, "%s", err[0] ? err : "The transaction could not be saved.");
        return;
    }
    bool was_editing = p->form_editing;
    p->form_open = false;
    p->dirty = true;
    cui_toast(ui, was_editing ? "Transaction updated" : "Transaction added", .tone = CUI_TONE_SUCCESS);
}

/* --- filters ------------------------------------------------------------ */

static bool filters_active(const tx_page *p) {
    return p->search[0] || p->filter_type != 0 || p->filter_account != 0 || p->filter_category != 0;
}

static void clear_filters(tx_page *p) {
    p->search[0] = '\0';
    p->filter_type = 0;
    p->filter_account = 0;
    p->filter_category = 0;
}

static bool tx_matches(const tx_page *p, const transaction *t) {
    if (p->filter_type == 1 && t->type != TRANSACTION_TYPE_INCOME) return false;
    if (p->filter_type == 2 && t->type != TRANSACTION_TYPE_EXPENSE) return false;
    if (p->filter_account > 0 && p->filter_account <= p->account_count &&
        t->account_id != p->accounts[p->filter_account - 1].id)
        return false;
    if (p->filter_category > 0 && p->filter_category <= p->category_count &&
        t->category_id != p->categories[p->filter_category - 1].id)
        return false;
    if (p->search[0]) {
        bool found = contains_nocase(t->note, p->search) || contains_nocase(t->date, p->search) ||
                     contains_nocase(account_name(p, t->account_id), p->search) ||
                     contains_nocase(category_name(p, t->category_id), p->search);
        if (!found) return false;
    }
    return true;
}

/* --- drawing ------------------------------------------------------------ */

static void draw_toolbar(cui_ctx *ui, tx_page *p, bool narrow) {
    cui_row(ui, .width = CUI_FILL, .gap = 10, .align = CUI_ALIGN_CENTER) {
        cui_box(ui, .width = CUI_GROW(1), .max_width = 360) {
            cui_search(ui, "tx-search", p->search, sizeof p->search, .placeholder = "Search transactions");
        }
        cui_spacer(ui);
        if (cui_button(ui, narrow ? "New" : "New transaction", .icon = CUI_ICON_PLUS, .variant = CUI_BUTTON_PRIMARY,
                       .tooltip = "New transaction", .shortcut = "Ctrl N"))
            open_new_form(p);
    }
}

static void draw_filters(cui_ctx *ui, tx_page *p) {
    static const char *type_items[] = { "All", "Income", "Expense" };
    cui_row(ui, .width = CUI_FILL, .gap = 10, .align = CUI_ALIGN_CENTER, .wrap = true) {
        cui_segmented(ui, "tx-filter-type", type_items, 3, &p->filter_type, .size = CUI_SIZE_SM);
        cui_select(ui, "tx-filter-account", p->account_filter_names, p->account_count + 1, &p->filter_account,
                   .width = CUI_PX(170));
        cui_select(ui, "tx-filter-category", p->category_filter_names, p->category_count + 1, &p->filter_category,
                   .width = CUI_PX(180));
        if (filters_active(p) && cui_button(ui, "Clear filters", .size = CUI_SIZE_SM, .variant = CUI_BUTTON_GHOST))
            clear_filters(p);
    }
}

static void draw_table(cui_ctx *ui, tx_page *p) {
    const cui_table_column cols[] = {
        { "Date", CUI_PX(96), CUI_TEXT_LEFT, false },
        { "Type", CUI_PX(104), CUI_TEXT_LEFT, false },
        { "Account", CUI_PX(100), CUI_TEXT_LEFT, false },
        { "Category", CUI_PX(100), CUI_TEXT_LEFT, false },
        { "Note", CUI_FILL, CUI_TEXT_LEFT, false },
        { "Amount (DZD)", CUI_PX(112), CUI_TEXT_RIGHT, false },
        { "", CUI_PX(76), CUI_TEXT_RIGHT, false },
    };
    cui_card(ui, .width = CUI_FILL, .height = CUI_FILL, .pad = 0, .gap = 0) {
        cui_table(ui, "tx-table", cols, (int)(sizeof cols / sizeof cols[0]), .height = CUI_FILL, .compact = true) {
            for (int i = 0; i < p->tx_count; i++) {
                const transaction *t = &p->txs[i];
                if (!tx_matches(p, t)) continue;
                cui_push_id_int(ui, (int)t->id);
                cui_table_row(ui, false);

                cui_table_cell_text(ui, t->date);

                bool income = t->type == TRANSACTION_TYPE_INCOME;
                cui_table_cell(ui);
                cui_badge(ui, income ? "Income" : "Expense", .tone = income ? CUI_TONE_SUCCESS : CUI_TONE_NEUTRAL, .dot = true);

                cui_table_cell(ui);
                cui_text(ui, account_name(p, t->account_id), .nowrap = true);

                cui_table_cell(ui);
                cui_text(ui, category_name(p, t->category_id), .nowrap = true,
                         .color = t->category_id == TRANSACTION_NO_CATEGORY ? CUI_COLOR_TEXT_MUTED : CUI_COLOR_FOREGROUND);

                cui_table_cell(ui);
                cui_text(ui, t->note[0] ? t->note : "\xe2\x80\x94", .nowrap = true,
                         .color = t->note[0] ? CUI_COLOR_FOREGROUND : CUI_COLOR_TEXT_MUTED);

                char amount[40];
                money_format(income ? t->amount : -t->amount, true, amount, sizeof amount);
                cui_table_cell(ui);
                cui_text(ui, amount, .font = CUI_FONT_MEDIUM, .tabular = true, .nowrap = true, .width = CUI_FILL,
                         .align = CUI_TEXT_RIGHT, .color = income ? CUI_COLOR_SUCCESS : CUI_COLOR_FOREGROUND);

                cui_table_cell(ui);
                cui_row(ui, .width = CUI_FILL, .gap = 2, .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_END) {
                    if (cui_icon_button(ui, CUI_ICON_PENCIL, .size = CUI_SIZE_SM, .tooltip = "Edit transaction"))
                        open_edit_form(p, t);
                    if (cui_icon_button(ui, CUI_ICON_TRASH_2, .size = CUI_SIZE_SM, .tooltip = "Delete transaction"))
                        open_delete(p, t);
                }
                cui_pop_id(ui);
            }
        }
    }
}

static void draw_list(cui_ctx *ui, tx_page *p) {
    int matches = 0;
    for (int i = 0; i < p->tx_count; i++) {
        if (tx_matches(p, &p->txs[i])) matches++;
    }

    if (p->tx_count == 0) {
        cui_card(ui, .width = CUI_FILL, .height = CUI_FILL, .pad = 24) {
            if (cui_empty_state(ui, "No transactions yet", .icon = CUI_ICON_WALLET,
                                .description = "Record your first income or expense to start tracking your money.",
                                .action = "New transaction"))
                open_new_form(p);
        }
        return;
    }
    if (matches == 0) {
        cui_card(ui, .width = CUI_FILL, .height = CUI_FILL, .pad = 24) {
            if (cui_empty_state(ui, "No matching transactions", .icon = CUI_ICON_FILTER,
                                .description = "Change the search or the filters to see more transactions.",
                                .action = "Clear filters"))
                clear_filters(p);
        }
        return;
    }
    draw_table(ui, p);
}

static void draw_form_dialog(cui_ctx *ui, tx_page *p) {
    cui_dialog(ui, p->form_editing ? "Edit transaction" : "New transaction", &p->form_open, .width = 460) {
        static const char *type_items[] = { "Income", "Expense" };
        if (cui_segmented(ui, "tx-form-type", type_items, 2, &p->form_type, .full_width = true)) {
            build_form_categories(p, TRANSACTION_NO_CATEGORY);
        }

        int64_t parsed = 0;
        bool amount_ok = money_parse_amount(p->form_amount, &parsed);
        int amount_flags = cui_input(ui, "tx-form-amount", p->form_amount, sizeof p->form_amount,
                                     .label = "Amount", .placeholder = "0", .suffix = "DZD", .autofocus = true,
                                     .error = (p->form_tried && !amount_ok)
                                                  ? (p->form_amount[0] ? "Use digits only." : "Enter an amount.")
                                                  : NULL);
        if (amount_flags & CUI_CHANGED) p->form_error[0] = '\0';

        if (p->form_account_count > 0) {
            if (p->form_account < 0 || p->form_account >= p->form_account_count) p->form_account = 0;
            cui_select(ui, "tx-form-account", p->form_account_names, p->form_account_count, &p->form_account,
                       .label = "Account");
        } else {
            cui_alert(ui, "No active accounts. Add an account, or restore an archived one, before adding a transaction.",
                      .tone = CUI_TONE_WARNING);
        }

        if (p->form_category < 0 || p->form_category >= p->form_category_count) p->form_category = 0;
        cui_select(ui, "tx-form-category", p->form_category_names, p->form_category_count, &p->form_category,
                   .label = "Category");

        cui_date_picker(ui, "tx-form-date", &p->form_date, .label = "Date");
        cui_input(ui, "tx-form-note", p->form_note, sizeof p->form_note, .label = "Note", .placeholder = "Optional");

        if (p->form_error[0]) cui_alert(ui, p->form_error, .tone = CUI_TONE_DANGER);

        cui_dialog_footer(ui) {
            if (cui_button(ui, "Cancel")) p->form_open = false;
            if (cui_button(ui, p->form_editing ? "Save changes" : "Add transaction", .variant = CUI_BUTTON_PRIMARY))
                save_form(ui, p);
        }
    }
}

static void draw_delete_dialog(cui_ctx *ui, tx_page *p) {
    cui_dialog(ui, "Delete transaction", &p->delete_open, .width = 420) {
        cui_text(ui, "This action cannot be undone.", .color = CUI_COLOR_TEXT_SECONDARY);
        if (p->delete_summary[0]) cui_text(ui, p->delete_summary, .font = CUI_FONT_MEDIUM);
        if (p->delete_error[0]) cui_alert(ui, p->delete_error, .tone = CUI_TONE_DANGER);
        cui_dialog_footer(ui) {
            if (cui_button(ui, "Cancel")) p->delete_open = false;
            if (cui_button(ui, "Delete", .variant = CUI_BUTTON_DANGER)) {
                char err[PAGE_ERR_CAP] = { 0 };
                if (transaction_service_delete(p->db, p->delete_id, err, sizeof err) == REPO_OK) {
                    p->delete_open = false;
                    p->dirty = true;
                    cui_toast(ui, "Transaction deleted", .tone = CUI_TONE_SUCCESS);
                } else {
                    snprintf(p->delete_error, sizeof p->delete_error, "%s",
                             err[0] ? err : "The transaction could not be deleted.");
                }
            }
        }
    }
}

void tx_page_draw(cui_ctx *ui, tx_page *p, bool narrow) {
    reload_if_dirty(p);

    if (!p->form_open && !p->delete_open && cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_N)) open_new_form(p);

    float pad = narrow ? 16.0f : 32.0f;
    cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .pad_x = pad, .pad_top = 16, .pad_bottom = 16, .gap = 12) {
        if (p->notice[0]) cui_alert(ui, p->notice, .tone = CUI_TONE_DANGER);
        draw_toolbar(ui, p, narrow);
        draw_filters(ui, p);
        draw_list(ui, p);
    }

    draw_form_dialog(ui, p);
    draw_delete_dialog(ui, p);
}
