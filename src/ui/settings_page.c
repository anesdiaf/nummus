#include "ui/settings_page.h"

#include <cui/cui_app.h>

#include "core/money.h"
#include "repositories/account_repository.h"
#include "services/settings_service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif

#define PAGE_ERR_CAP 256

struct settings_page {
    database *db;
    char db_path[1024];
    bool dirty;
    char notice[PAGE_ERR_CAP];
    char status[PAGE_ERR_CAP];

    app_settings settings;
    bool settings_loaded;

    int currency_idx;
    int date_format_idx;

    char export_path[1024];
    char restore_path[1024];
    char backup_path[1024];
    char restore_message[PAGE_ERR_CAP];
    bool restore_ok;

    /* Export modal */
    bool export_open;
    cui_date_range export_range;
    int export_type_idx;    /* 0 all, 1 income, 2 expense */
    int export_account_idx; /* 0 all, else index into accounts */
    account *accounts;
    int account_count;
    const char **account_items;
    int account_item_count;
};

static const char *currency_items[] = { "DZD", "USD", "EUR" };
static const char *date_format_items[] = { "YYYY-MM-DD", "DD/MM/YYYY", "MM/DD/YYYY" };
static const char *export_type_items[] = { "All", "Income", "Expense" };

static void free_accounts(settings_page *p) {
    account_list_free(p->accounts);
    free(p->account_items);
    p->accounts = NULL;
    p->account_count = 0;
    p->account_items = NULL;
    p->account_item_count = 0;
}

static void load_accounts(settings_page *p) {
    free_accounts(p);
    account_list(p->db, &p->accounts, &p->account_count, NULL, 0);
    int n = p->account_count + 1;
    p->account_items = calloc((size_t)n, sizeof *p->account_items);
    if (!p->account_items) {
        p->account_item_count = 0;
        return;
    }
    p->account_items[0] = "All accounts";
    for (int i = 0; i < p->account_count; i++) p->account_items[i + 1] = p->accounts[i].name;
    p->account_item_count = n;
}

static void reload(settings_page *p) {
    p->notice[0] = '\0';
    char err[PAGE_ERR_CAP] = { 0 };
    if (settings_load(p->db, &p->settings, err, sizeof err) != REPO_OK) {
        snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "Settings could not be loaded.");
    }
    p->settings_loaded = true;

    p->currency_idx = 0;
    for (int i = 0; i < 3; i++) if (strcmp(currency_items[i], p->settings.currency) == 0) p->currency_idx = i;
    p->date_format_idx = 0;
    for (int i = 0; i < 3; i++) if (strcmp(date_format_items[i], p->settings.date_format) == 0) p->date_format_idx = i;

    /* default paths */
    char dir[1024];
    size_t len = strlen(p->db_path);
    while (len > 0 && p->db_path[len - 1] != '/' && p->db_path[len - 1] != '\\') len--;
    if (len > 0 && len < sizeof dir) {
        memcpy(dir, p->db_path, len);
        dir[len] = '\0';
        snprintf(p->export_path, sizeof p->export_path, "%stransactions-export.csv", dir);
    } else {
        snprintf(p->export_path, sizeof p->export_path, "transactions-export.csv");
    }

    p->dirty = false;
}

settings_page *settings_page_create(database *db, const char *db_path, char *err, size_t err_cap) {
    settings_page *p = calloc(1, sizeof *p);
    if (!p) {
        if (err && err_cap > 0) snprintf(err, err_cap, "Not enough memory to open the settings page.");
        return NULL;
    }
    p->db = db;
    if (db_path) snprintf(p->db_path, sizeof p->db_path, "%s", db_path);
    p->dirty = true;
    return p;
}

void settings_page_destroy(settings_page *p) {
    if (!p) return;
    free_accounts(p);
    free(p);
}

void settings_page_mark_dirty(settings_page *p) {
    if (p) p->dirty = true;
}

static void reset_export_filters(settings_page *p) {
    p->export_range = (cui_date_range){ { 0, 0, 0 }, { 0, 0, 0 } };
    p->export_type_idx = 0;
    p->export_account_idx = 0;
}

static void date_to_iso(cui_date d, char *out, size_t cap) {
    if (d.year <= 0) { out[0] = '\0'; return; }
    snprintf(out, cap, "%04d-%02d-%02d", d.year, d.month, d.day);
}

static void draw_export_dialog(cui_ctx *ui, settings_page *p) {
    cui_dialog(ui, "Export transactions", &p->export_open, .width = 460) {
        cui_text(ui, "Choose which data to export.", .color = CUI_COLOR_TEXT_SECONDARY);

        cui_date_range_picker(ui, "export-range", &p->export_range, .label = "Date range");

        cui_select(ui, "export-type", export_type_items, 3, &p->export_type_idx, .label = "Type");
        if (p->account_item_count > 0) {
            cui_select(ui, "export-account", p->account_items, p->account_item_count, &p->export_account_idx, .label = "Account");
        }

        cui_dialog_footer(ui) {
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, "Cancel")) p->export_open = false;
                if (cui_button(ui, "Reset filters")) reset_export_filters(p);
                if (cui_button(ui, "Export", .variant = CUI_BUTTON_PRIMARY)) {
                    char path[1024] = { 0 };
                    if (cui_app_file_dialog(NULL, &(cui_file_dialog_opts){ .kind = CUI_FILE_SAVE, .title = "Export transactions",
                                                                      .filter_name = "CSV file", .filter = "csv",
                                                                      .default_name = "transactions-export.csv" },
                                            path, sizeof path)) {
                        int64_t account_id = 0;
                        if (p->export_account_idx > 0 && p->export_account_idx <= p->account_count) {
                            account_id = p->accounts[p->export_account_idx - 1].id;
                        }
                        char from[11], to[11];
                        date_to_iso(p->export_range.start, from, sizeof from);
                        date_to_iso(p->export_range.end, to, sizeof to);
                        char err[PAGE_ERR_CAP] = { 0 };
                        if (settings_export_csv_filtered(p->db, path, from, to, account_id, p->export_type_idx, err, sizeof err) == REPO_OK) {
                            p->notice[0] = '\0';
                            snprintf(p->export_path, sizeof p->export_path, "%s", path);
                            snprintf(p->status, sizeof p->status, "Exported to %s", path);
                            cui_toast(ui, "Export complete", .tone = CUI_TONE_SUCCESS);
                            p->export_open = false;
                        } else {
                            p->status[0] = '\0';
                            snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "Export failed.");
                            cui_toast(ui, err[0] ? err : "Export failed.", .tone = CUI_TONE_DANGER);
                        }
                    }
                }
            }
        }
    }
}

void settings_page_draw(cui_ctx *ui, settings_page *p, bool narrow) {
    if (p->dirty) reload(p);

    float pad = narrow ? 16.0f : 32.0f;
    cui_scroll(ui, .id = "settings-scroll", .width = CUI_FILL, .height = CUI_FILL, .pad = pad, .gap = 14, .fade_edges = true) {
        if (p->notice[0]) cui_alert(ui, p->notice, .tone = CUI_TONE_DANGER);
        if (p->status[0]) cui_alert(ui, p->status, .tone = CUI_TONE_SUCCESS);

        /* Appearance */
        cui_card(ui, .width = CUI_FILL, .pad = 16, .gap = 8) {
            cui_text(ui, "Appearance", .font = CUI_FONT_MEDIUM, .size = 15);
            cui_text(ui, "Dark theme is the default and only theme in this build.", .size = 12, .color = CUI_COLOR_TEXT_MUTED);
        }

        /* Preferences */
        cui_card(ui, .width = CUI_FILL, .pad = 16, .gap = 8) {
            cui_text(ui, "Preferences", .font = CUI_FONT_MEDIUM, .size = 15);
            if (cui_select(ui, "set-currency", currency_items, 3, &p->currency_idx, .label = "Currency")) {
                snprintf(p->settings.currency, sizeof p->settings.currency, "%s", currency_items[p->currency_idx]);
            }
            if (cui_select(ui, "set-datefmt", date_format_items, 3, &p->date_format_idx, .label = "Date format")) {
                snprintf(p->settings.date_format, sizeof p->settings.date_format, "%s", date_format_items[p->date_format_idx]);
            }
            if (cui_button(ui, "Save preferences", .variant = CUI_BUTTON_PRIMARY)) {
                snprintf(p->settings.currency, sizeof p->settings.currency, "%s", currency_items[p->currency_idx]);
                snprintf(p->settings.date_format, sizeof p->settings.date_format, "%s", date_format_items[p->date_format_idx]);
                char err[PAGE_ERR_CAP] = { 0 };
                if (settings_save(p->db, &p->settings, err, sizeof err) == REPO_OK) {
                    p->status[0] = '\0';
                    snprintf(p->status, sizeof p->status, "Preferences saved.");
                    p->notice[0] = '\0';
                } else {
                    p->status[0] = '\0';
                    snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "Could not save preferences.");
                }
            }
        }

        /* CSV export */
        cui_card(ui, .width = CUI_FILL, .pad = 16, .gap = 8) {
            cui_text(ui, "Export", .font = CUI_FONT_MEDIUM, .size = 15);
            if (cui_button(ui, "Export transactions", .variant = CUI_BUTTON_PRIMARY)) {
                load_accounts(p);
                reset_export_filters(p);
                p->export_open = true;
            }
            if (p->export_path[0]) {
                char line[1100];
                snprintf(line, sizeof line, "Last export: %s", p->export_path);
                cui_text(ui, line, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
            }
        }

        /* Backup */
        cui_card(ui, .width = CUI_FILL, .pad = 16, .gap = 8) {
            cui_text(ui, "Backup", .font = CUI_FONT_MEDIUM, .size = 15);
            if (cui_button(ui, "Create backup now", .variant = CUI_BUTTON_PRIMARY)) {
                char out[1024] = { 0 };
                char err[PAGE_ERR_CAP] = { 0 };
                if (settings_backup(p->db, p->db_path, out, sizeof out, err, sizeof err) == REPO_OK) {
                    p->notice[0] = '\0';
                    snprintf(p->status, sizeof p->status, "Backup created.");
                    snprintf(p->backup_path, sizeof p->backup_path, "%s", out);
                    cui_toast(ui, "Backup created", .tone = CUI_TONE_SUCCESS);
                } else {
                    p->status[0] = '\0';
                    snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "Backup failed.");
                    p->backup_path[0] = '\0';
                }
            }
            if (p->backup_path[0]) {
                char line[1100];
                snprintf(line, sizeof line, "Last backup: %s", p->backup_path);
                cui_text(ui, line, .size = 12, .color = CUI_COLOR_TEXT_MUTED);
            }
        }

        /* Restore */
        cui_card(ui, .width = CUI_FILL, .pad = 16, .gap = 8) {
            cui_text(ui, "Restore", .font = CUI_FONT_MEDIUM, .size = 15);
            cui_text(ui, "Restoring replaces the current database. A recovery copy is kept beside it.", .size = 12,
                     .color = CUI_COLOR_TEXT_MUTED);
            if (cui_button(ui, "Choose backup file and restore", .variant = CUI_BUTTON_DANGER)) {
                char backup_dir[1024] = { 0 };
                size_t len = strlen(p->db_path);
                while (len > 0 && p->db_path[len - 1] != '/' && p->db_path[len - 1] != '\\') len--;
                if (len > 0 && len + 8 < sizeof backup_dir) {
                    memcpy(backup_dir, p->db_path, len);
                    snprintf(backup_dir + len, sizeof backup_dir - len, "backups%c", '\\');
                }
                /* Make sure the folder exists. */
                _mkdir(backup_dir);

                /* Open the dialog in the backups folder. The open dialog uses
                 * the current directory as its starting folder. */
                char saved_cwd[1024] = { 0 };
#ifdef _WIN32
                _getcwd(saved_cwd, sizeof saved_cwd);
                _chdir(backup_dir);
#else
                getcwd(saved_cwd, sizeof saved_cwd);
                chdir(backup_dir);
#endif

                char path[1024] = { 0 };
                if (cui_app_file_dialog(NULL, &(cui_file_dialog_opts){ .kind = CUI_FILE_OPEN, .title = "Choose a backup file",
                                                                  .filter_name = "Nummus database", .filter = "db;bak" },
                                        path, sizeof path)) {
                    char err[PAGE_ERR_CAP] = { 0 };
                    if (settings_restore(p->db, p->db_path, path, err, sizeof err) == REPO_OK) {
                        p->notice[0] = '\0';
                        p->status[0] = '\0';
                        snprintf(p->restore_message, sizeof p->restore_message, "Restored from %s. Restart the app to reload.", path);
                        p->restore_ok = true;
                        cui_toast(ui, "Database restored", .tone = CUI_TONE_SUCCESS);
                    } else {
                        p->status[0] = '\0';
                        snprintf(p->restore_message, sizeof p->restore_message, "%s", err[0] ? err : "Restore failed.");
                        p->restore_ok = false;
                        cui_toast(ui, p->restore_message, .tone = CUI_TONE_DANGER);
                    }
                }
#ifdef _WIN32
                if (saved_cwd[0]) _chdir(saved_cwd);
#else
                if (saved_cwd[0]) chdir(saved_cwd);
#endif
            }
            if (p->restore_message[0]) {
                cui_text(ui, p->restore_message, .size = 12,
                         .color = p->restore_ok ? CUI_COLOR_SUCCESS : CUI_COLOR_DANGER);
            }
        }
    }

    draw_export_dialog(ui, p);
}
