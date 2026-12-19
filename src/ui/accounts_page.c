#include "ui/accounts_page.h"

#include "core/money.h"
#include "repositories/account_repository.h"
#include "services/account_service.h"
#include "services/transaction_service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE_ERR_CAP 256
#define BALANCE_TEXT_MAX 32

struct accounts_page {
    database *db;

    account *accounts;
    int account_count;
    int64_t *balances;   /* per account; valid when balance_ok[i] is true */
    bool *balance_ok;
    bool dirty;
    char notice[PAGE_ERR_CAP];

    /* Create/edit dialog. */
    bool form_open;
    bool form_editing;
    bool form_tried;
    int64_t form_id;
    bool form_archived;
    char form_name[ACCOUNT_NAME_MAX];
    int form_type; /* account_type values */
    char form_balance[BALANCE_TEXT_MAX];
    char form_error[PAGE_ERR_CAP];

    /* Delete confirmation dialog. */
    bool delete_open;
    bool delete_blocked; /* the account is in use; offer archive instead */
    int64_t delete_id;
    char delete_name[ACCOUNT_NAME_MAX];
    char delete_error[PAGE_ERR_CAP];
};

/* --- small helpers ------------------------------------------------------ */

static const char *type_label(account_type type) {
    switch (type) {
    case ACCOUNT_TYPE_BANK: return "Bank";
    case ACCOUNT_TYPE_SAVINGS: return "Savings";
    case ACCOUNT_TYPE_CASH:
    default: return "Cash";
    }
}

static bool name_is_blank(const char *name) {
    for (; *name; name++) {
        if (*name != ' ' && *name != '\t') return false;
    }
    return true;
}

/* Parses an initial balance: digits with an optional leading minus sign. */
static bool parse_balance(const char *text, int64_t *out) {
    if (!text || !text[0]) return false;
    bool negative = text[0] == '-';
    int64_t value = 0;
    if (!money_parse_amount(negative ? text + 1 : text, &value)) return false;
    *out = negative ? -value : value;
    return true;
}

/* --- loading ------------------------------------------------------------ */

static void free_data(accounts_page *p) {
    account_list_free(p->accounts);
    free(p->balances);
    free(p->balance_ok);
    p->accounts = NULL;
    p->account_count = 0;
    p->balances = NULL;
    p->balance_ok = NULL;
}

static void reload(accounts_page *p) {
    p->notice[0] = '\0';
    char err[PAGE_ERR_CAP] = { 0 };
    account *accounts = NULL;
    int count = 0;
    if (account_service_list(p->db, &accounts, &count, err, sizeof err) != REPO_OK) {
        snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "The accounts could not be loaded.");
        p->dirty = false;
        return;
    }

    int64_t *balances = count > 0 ? calloc((size_t)count, sizeof *balances) : NULL;
    bool *ok = count > 0 ? calloc((size_t)count, sizeof *ok) : NULL;
    if (count > 0 && (!balances || !ok)) {
        free(balances);
        free(ok);
        account_list_free(accounts);
        snprintf(p->notice, sizeof p->notice, "Not enough memory to load the accounts page.");
        p->dirty = false;
        return;
    }

    /* Balances come from the tested service calculation, so the page never
     * re-implements the balance rule. */
    for (int i = 0; i < count; i++) {
        char berr[PAGE_ERR_CAP] = { 0 };
        repo_status st = transaction_service_account_balance(p->db, accounts[i].id, &balances[i], berr, sizeof berr);
        ok[i] = st == REPO_OK;
    }

    free_data(p);
    p->accounts = accounts;
    p->account_count = count;
    p->balances = balances;
    p->balance_ok = ok;
    p->dirty = false;
}

accounts_page *accounts_page_create(database *db, char *err, size_t err_cap) {
    accounts_page *p = calloc(1, sizeof *p);
    if (!p) {
        if (err && err_cap > 0) snprintf(err, err_cap, "Not enough memory to open the accounts page.");
        return NULL;
    }
    p->db = db;
    p->dirty = true;
    return p;
}

void accounts_page_destroy(accounts_page *p) {
    if (!p) return;
    free_data(p);
    free(p);
}

void accounts_page_mark_dirty(accounts_page *p) {
    if (p) p->dirty = true;
}

/* --- form state --------------------------------------------------------- */

static void open_new_form(accounts_page *p) {
    p->form_editing = false;
    p->form_tried = false;
    p->form_id = 0;
    p->form_archived = false;
    p->form_name[0] = '\0';
    p->form_type = (int)ACCOUNT_TYPE_CASH;
    snprintf(p->form_balance, sizeof p->form_balance, "0");
    p->form_error[0] = '\0';
    p->form_open = true;
}

static void open_edit_form(accounts_page *p, const account *a) {
    p->form_editing = true;
    p->form_tried = false;
    p->form_id = a->id;
    p->form_archived = a->archived;
    snprintf(p->form_name, sizeof p->form_name, "%s", a->name);
    p->form_type = (int)a->type;
    snprintf(p->form_balance, sizeof p->form_balance, "%lld", (long long)a->initial_balance);
    p->form_error[0] = '\0';
    p->form_open = true;
}

static void open_delete(accounts_page *p, const account *a) {
    p->delete_id = a->id;
    snprintf(p->delete_name, sizeof p->delete_name, "%s", a->name);
    p->delete_blocked = false;
    p->delete_error[0] = '\0';
    p->delete_open = true;
}

static void save_form(cui_ctx *ui, accounts_page *p) {
    p->form_tried = true;
    p->form_error[0] = '\0';

    if (name_is_blank(p->form_name)) {
        snprintf(p->form_error, sizeof p->form_error, "Enter an account name.");
        return;
    }
    int64_t balance = 0;
    if (!parse_balance(p->form_balance, &balance)) {
        snprintf(p->form_error, sizeof p->form_error,
                 "Enter the initial balance as a whole number, with digits only.");
        return;
    }

    account a;
    memset(&a, 0, sizeof a);
    a.id = p->form_id;
    snprintf(a.name, sizeof a.name, "%s", p->form_name);
    a.type = (account_type)p->form_type;
    a.initial_balance = balance;
    a.archived = p->form_archived;

    char err[PAGE_ERR_CAP] = { 0 };
    int64_t new_id = 0;
    repo_status st = p->form_editing ? account_service_update(p->db, &a, err, sizeof err)
                                     : account_service_create(p->db, &a, &new_id, err, sizeof err);
    if (st != REPO_OK) {
        snprintf(p->form_error, sizeof p->form_error, "%s", err[0] ? err : "The account could not be saved.");
        return;
    }
    bool was_editing = p->form_editing;
    p->form_open = false;
    p->dirty = true;
    cui_toast(ui, was_editing ? "Account updated" : "Account added", .tone = CUI_TONE_SUCCESS);
}

/* --- drawing ------------------------------------------------------------ */

static void draw_toolbar(cui_ctx *ui, accounts_page *p, bool narrow) {
    cui_row(ui, .width = CUI_FILL, .gap = 10, .align = CUI_ALIGN_CENTER) {
        cui_text(ui, "Balances include every recorded transaction.", .color = CUI_COLOR_TEXT_MUTED);
        cui_spacer(ui);
        if (cui_button(ui, narrow ? "New" : "New account", .icon = CUI_ICON_PLUS, .variant = CUI_BUTTON_PRIMARY,
                       .tooltip = "New account", .shortcut = "Ctrl N"))
            open_new_form(p);
    }
}

static void draw_table(cui_ctx *ui, accounts_page *p) {
    const cui_table_column cols[] = {
        { "Account", CUI_FILL, CUI_TEXT_LEFT, false },
        { "Type", CUI_PX(92), CUI_TEXT_LEFT, false },
        { "Initial (DZD)", CUI_PX(130), CUI_TEXT_RIGHT, false },
        { "Balance (DZD)", CUI_PX(130), CUI_TEXT_RIGHT, false },
        { "Status", CUI_PX(96), CUI_TEXT_LEFT, false },
        { "", CUI_PX(106), CUI_TEXT_RIGHT, false },
    };
    cui_card(ui, .width = CUI_FILL, .height = CUI_FILL, .pad = 0, .gap = 0) {
        cui_table(ui, "acc-table", cols, (int)(sizeof cols / sizeof cols[0]), .height = CUI_FILL, .compact = true) {
            for (int i = 0; i < p->account_count; i++) {
                const account *a = &p->accounts[i];
                cui_push_id_int(ui, (int)a->id);
                cui_table_row(ui, false);

                cui_table_cell(ui);
                cui_text(ui, a->name, .nowrap = true,
                         .color = a->archived ? CUI_COLOR_TEXT_MUTED : CUI_COLOR_FOREGROUND);

                cui_table_cell(ui);
                cui_text(ui, type_label(a->type), .nowrap = true);

                char amount[BALANCE_TEXT_MAX];
                money_format(a->initial_balance, false, amount, sizeof amount);
                cui_table_cell(ui);
                cui_text(ui, amount, .tabular = true, .nowrap = true, .width = CUI_FILL, .align = CUI_TEXT_RIGHT,
                         .color = CUI_COLOR_TEXT_SECONDARY);

                cui_table_cell(ui);
                if (p->balance_ok[i]) {
                    money_format(p->balances[i], false, amount, sizeof amount);
                    cui_text(ui, amount, .font = CUI_FONT_MEDIUM, .tabular = true, .nowrap = true, .width = CUI_FILL,
                             .align = CUI_TEXT_RIGHT,
                             .color = p->balances[i] < 0 ? CUI_COLOR_DANGER : CUI_COLOR_FOREGROUND);
                } else {
                    cui_text(ui, "Out of range", .nowrap = true, .width = CUI_FILL, .align = CUI_TEXT_RIGHT,
                             .color = CUI_COLOR_WARNING);
                }

                cui_table_cell(ui);
                cui_badge(ui, a->archived ? "Archived" : "Active",
                          .tone = a->archived ? CUI_TONE_NEUTRAL : CUI_TONE_SUCCESS, .dot = true);

                cui_table_cell(ui);
                cui_row(ui, .width = CUI_FILL, .gap = 2, .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_END) {
                    if (cui_icon_button(ui, CUI_ICON_PENCIL, .size = CUI_SIZE_SM, .tooltip = "Edit account"))
                        open_edit_form(p, a);
                    if (a->archived) {
                        if (cui_icon_button(ui, CUI_ICON_ROTATE_CCW, .size = CUI_SIZE_SM, .tooltip = "Restore account")) {
                            char err[PAGE_ERR_CAP] = { 0 };
                            if (account_service_set_archived(p->db, a->id, false, err, sizeof err) == REPO_OK) {
                                p->dirty = true;
                                cui_toast(ui, "Account restored", .tone = CUI_TONE_SUCCESS);
                            } else {
                                snprintf(p->notice, sizeof p->notice, "%s",
                                         err[0] ? err : "The account could not be restored.");
                            }
                        }
                    } else {
                        if (cui_icon_button(ui, CUI_ICON_ARCHIVE, .size = CUI_SIZE_SM, .tooltip = "Archive account")) {
                            char err[PAGE_ERR_CAP] = { 0 };
                            if (account_service_set_archived(p->db, a->id, true, err, sizeof err) == REPO_OK) {
                                p->dirty = true;
                                cui_toast(ui, "Account archived", .tone = CUI_TONE_SUCCESS);
                            } else {
                                snprintf(p->notice, sizeof p->notice, "%s",
                                         err[0] ? err : "The account could not be archived.");
                            }
                        }
                    }
                    if (cui_icon_button(ui, CUI_ICON_TRASH_2, .size = CUI_SIZE_SM, .tooltip = "Delete account"))
                        open_delete(p, a);
                }
                cui_pop_id(ui);
            }
        }
    }
}

static void draw_list(cui_ctx *ui, accounts_page *p) {
    if (p->account_count == 0) {
        cui_card(ui, .width = CUI_FILL, .height = CUI_FILL, .pad = 24) {
            if (cui_empty_state(ui, "No accounts yet", .icon = CUI_ICON_WALLET,
                                .description = "Add an account, such as cash or a bank account, to record income and expenses.",
                                .action = "New account"))
                open_new_form(p);
        }
        return;
    }
    draw_table(ui, p);
}

static void draw_form_dialog(cui_ctx *ui, accounts_page *p) {
    cui_dialog(ui, p->form_editing ? "Edit account" : "New account", &p->form_open, .width = 440) {
        int name_flags = cui_input(ui, "acc-form-name", p->form_name, sizeof p->form_name, .label = "Name",
                                   .placeholder = "For example: Bank account", .autofocus = true,
                                   .error = (p->form_tried && name_is_blank(p->form_name)) ? "Enter an account name." : NULL);
        if (name_flags & CUI_CHANGED) p->form_error[0] = '\0';

        static const char *type_items[] = { "Cash", "Bank", "Savings" };
        if (p->form_type < 0 || p->form_type > 2) p->form_type = 0;
        cui_select(ui, "acc-form-type", type_items, 3, &p->form_type, .label = "Type");

        int64_t parsed = 0;
        bool balance_ok = parse_balance(p->form_balance, &parsed);
        int balance_flags = cui_input(ui, "acc-form-balance", p->form_balance, sizeof p->form_balance,
                                      .label = "Initial balance", .placeholder = "0", .suffix = "DZD",
                                      .hint = "The balance before any recorded transaction. Use a minus sign for a debt.",
                                      .error = (p->form_tried && !balance_ok)
                                                   ? (p->form_balance[0] ? "Use whole digits only, with an optional minus sign."
                                                                         : "Enter an amount. Use 0 for none.")
                                                   : NULL);
        if (balance_flags & CUI_CHANGED) p->form_error[0] = '\0';

        if (p->form_error[0]) cui_alert(ui, p->form_error, .tone = CUI_TONE_DANGER);

        cui_dialog_footer(ui) {
            if (cui_button(ui, "Cancel")) p->form_open = false;
            if (cui_button(ui, p->form_editing ? "Save changes" : "Add account", .variant = CUI_BUTTON_PRIMARY))
                save_form(ui, p);
        }
    }
}

static void draw_delete_dialog(cui_ctx *ui, accounts_page *p) {
    cui_dialog(ui, "Delete account", &p->delete_open, .width = 440) {
        cui_text(ui, "This action cannot be undone.", .color = CUI_COLOR_TEXT_SECONDARY);
        char summary[160];
        snprintf(summary, sizeof summary, "Delete the account \"%s\"?", p->delete_name);
        cui_text(ui, summary, .font = CUI_FONT_MEDIUM);
        if (p->delete_error[0]) cui_alert(ui, p->delete_error, .tone = CUI_TONE_DANGER);
        cui_dialog_footer(ui) {
            if (cui_button(ui, "Cancel")) p->delete_open = false;
            if (p->delete_blocked) {
                if (cui_button(ui, "Archive account", .variant = CUI_BUTTON_PRIMARY)) {
                    char err[PAGE_ERR_CAP] = { 0 };
                    if (account_service_set_archived(p->db, p->delete_id, true, err, sizeof err) == REPO_OK) {
                        p->delete_open = false;
                        p->dirty = true;
                        cui_toast(ui, "Account archived", .tone = CUI_TONE_SUCCESS);
                    } else {
                        snprintf(p->delete_error, sizeof p->delete_error, "%s",
                                 err[0] ? err : "The account could not be archived.");
                    }
                }
            } else {
                if (cui_button(ui, "Delete", .variant = CUI_BUTTON_DANGER)) {
                    char err[PAGE_ERR_CAP] = { 0 };
                    repo_status st = account_service_delete(p->db, p->delete_id, err, sizeof err);
                    if (st == REPO_OK) {
                        p->delete_open = false;
                        p->dirty = true;
                        cui_toast(ui, "Account deleted", .tone = CUI_TONE_SUCCESS);
                    } else {
                        p->delete_blocked = st == REPO_ERR_CONFLICT;
                        snprintf(p->delete_error, sizeof p->delete_error, "%s",
                                 err[0] ? err : "The account could not be deleted.");
                    }
                }
            }
        }
    }
}

void accounts_page_draw(cui_ctx *ui, accounts_page *p, bool narrow) {
    if (p->dirty) reload(p);

    if (!p->form_open && !p->delete_open && cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_N)) open_new_form(p);

    float pad = narrow ? 16.0f : 32.0f;
    cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .pad_x = pad, .pad_top = 16, .pad_bottom = 16, .gap = 12) {
        if (p->notice[0]) cui_alert(ui, p->notice, .tone = CUI_TONE_DANGER);
        draw_toolbar(ui, p, narrow);
        draw_list(ui, p);
    }

    draw_form_dialog(ui, p);
    draw_delete_dialog(ui, p);
}
