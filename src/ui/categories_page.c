#include "ui/categories_page.h"

#include "repositories/category_repository.h"
#include "services/category_service.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE_ERR_CAP 256

struct categories_page {
    database *db;

    category *categories;
    int category_count;
    bool dirty;
    char notice[PAGE_ERR_CAP];

    /* Create/edit dialog. */
    bool form_open;
    bool form_editing;
    bool form_tried;
    int64_t form_id;
    bool form_archived;
    char form_name[CATEGORY_NAME_MAX];
    int form_kind; /* category_kind values */
    char form_error[PAGE_ERR_CAP];

    /* Delete confirmation dialog. */
    bool delete_open;
    bool delete_blocked; /* the category is in use; offer archive instead */
    int64_t delete_id;
    char delete_name[CATEGORY_NAME_MAX];
    char delete_error[PAGE_ERR_CAP];
};

/* --- small helpers ------------------------------------------------------ */

static bool name_is_blank(const char *name) {
    for (; *name; name++) {
        if (*name != ' ' && *name != '\t') return false;
    }
    return true;
}

/* --- loading ------------------------------------------------------------ */

static void reload(categories_page *p) {
    p->notice[0] = '\0';
    char err[PAGE_ERR_CAP] = { 0 };
    category *categories = NULL;
    int count = 0;
    if (category_service_list(p->db, &categories, &count, err, sizeof err) != REPO_OK) {
        snprintf(p->notice, sizeof p->notice, "%s", err[0] ? err : "The categories could not be loaded.");
        p->dirty = false;
        return;
    }
    category_list_free(p->categories);
    p->categories = categories;
    p->category_count = count;
    p->dirty = false;
}

categories_page *categories_page_create(database *db, char *err, size_t err_cap) {
    categories_page *p = calloc(1, sizeof *p);
    if (!p) {
        if (err && err_cap > 0) snprintf(err, err_cap, "Not enough memory to open the categories page.");
        return NULL;
    }
    p->db = db;
    p->dirty = true;
    return p;
}

void categories_page_destroy(categories_page *p) {
    if (!p) return;
    category_list_free(p->categories);
    free(p);
}

void categories_page_mark_dirty(categories_page *p) {
    if (p) p->dirty = true;
}

/* --- form state --------------------------------------------------------- */

static void open_new_form(categories_page *p) {
    p->form_editing = false;
    p->form_tried = false;
    p->form_id = 0;
    p->form_archived = false;
    p->form_name[0] = '\0';
    p->form_kind = (int)CATEGORY_KIND_EXPENSE;
    p->form_error[0] = '\0';
    p->form_open = true;
}

static void open_edit_form(categories_page *p, const category *c) {
    p->form_editing = true;
    p->form_tried = false;
    p->form_id = c->id;
    p->form_archived = c->archived;
    snprintf(p->form_name, sizeof p->form_name, "%s", c->name);
    p->form_kind = (int)c->kind;
    p->form_error[0] = '\0';
    p->form_open = true;
}

static void open_delete(categories_page *p, const category *c) {
    p->delete_id = c->id;
    snprintf(p->delete_name, sizeof p->delete_name, "%s", c->name);
    p->delete_blocked = false;
    p->delete_error[0] = '\0';
    p->delete_open = true;
}

static void save_form(cui_ctx *ui, categories_page *p) {
    p->form_tried = true;
    p->form_error[0] = '\0';

    if (name_is_blank(p->form_name)) {
        snprintf(p->form_error, sizeof p->form_error, "Enter a category name.");
        return;
    }

    category c;
    memset(&c, 0, sizeof c);
    c.id = p->form_id;
    snprintf(c.name, sizeof c.name, "%s", p->form_name);
    c.kind = p->form_kind == (int)CATEGORY_KIND_INCOME ? CATEGORY_KIND_INCOME : CATEGORY_KIND_EXPENSE;
    c.archived = p->form_archived;

    char err[PAGE_ERR_CAP] = { 0 };
    int64_t new_id = 0;
    repo_status st = p->form_editing ? category_service_update(p->db, &c, err, sizeof err)
                                     : category_service_create(p->db, &c, &new_id, err, sizeof err);
    if (st != REPO_OK) {
        snprintf(p->form_error, sizeof p->form_error, "%s", err[0] ? err : "The category could not be saved.");
        return;
    }
    bool was_editing = p->form_editing;
    p->form_open = false;
    p->dirty = true;
    cui_toast(ui, was_editing ? "Category updated" : "Category added", .tone = CUI_TONE_SUCCESS);
}

/* --- drawing ------------------------------------------------------------ */

static void draw_toolbar(cui_ctx *ui, categories_page *p, bool narrow) {
    cui_row(ui, .width = CUI_FILL, .gap = 10, .align = CUI_ALIGN_CENTER) {
        cui_text(ui, "Income categories match income. Expense categories match expenses.", .color = CUI_COLOR_TEXT_MUTED);
        cui_spacer(ui);
        if (cui_button(ui, narrow ? "New" : "New category", .icon = CUI_ICON_PLUS, .variant = CUI_BUTTON_PRIMARY,
                       .tooltip = "New category", .shortcut = "Ctrl N"))
            open_new_form(p);
    }
}

static void draw_table(cui_ctx *ui, categories_page *p) {
    const cui_table_column cols[] = {
        { "Category", CUI_FILL, CUI_TEXT_LEFT, false },
        { "Kind", CUI_PX(130), CUI_TEXT_LEFT, false },
        { "Status", CUI_PX(110), CUI_TEXT_LEFT, false },
        { "", CUI_PX(106), CUI_TEXT_RIGHT, false },
    };
    cui_card(ui, .width = CUI_FILL, .height = CUI_FILL, .pad = 0, .gap = 0) {
        cui_table(ui, "cat-table", cols, (int)(sizeof cols / sizeof cols[0]), .height = CUI_FILL, .compact = true) {
            for (int i = 0; i < p->category_count; i++) {
                const category *c = &p->categories[i];
                cui_push_id_int(ui, (int)c->id);
                cui_table_row(ui, false);

                cui_table_cell(ui);
                cui_text(ui, c->name, .nowrap = true,
                         .color = c->archived ? CUI_COLOR_TEXT_MUTED : CUI_COLOR_FOREGROUND);

                bool income = c->kind == CATEGORY_KIND_INCOME;
                cui_table_cell(ui);
                cui_badge(ui, income ? "Income" : "Expense", .tone = income ? CUI_TONE_SUCCESS : CUI_TONE_NEUTRAL,
                          .dot = true);

                cui_table_cell(ui);
                cui_badge(ui, c->archived ? "Archived" : "Active",
                          .tone = c->archived ? CUI_TONE_NEUTRAL : CUI_TONE_SUCCESS, .dot = true);

                cui_table_cell(ui);
                cui_row(ui, .width = CUI_FILL, .gap = 2, .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_END) {
                    if (cui_icon_button(ui, CUI_ICON_PENCIL, .size = CUI_SIZE_SM, .tooltip = "Edit category"))
                        open_edit_form(p, c);
                    if (c->archived) {
                        if (cui_icon_button(ui, CUI_ICON_ROTATE_CCW, .size = CUI_SIZE_SM, .tooltip = "Restore category")) {
                            char err[PAGE_ERR_CAP] = { 0 };
                            if (category_service_set_archived(p->db, c->id, false, err, sizeof err) == REPO_OK) {
                                p->dirty = true;
                                cui_toast(ui, "Category restored", .tone = CUI_TONE_SUCCESS);
                            } else {
                                snprintf(p->notice, sizeof p->notice, "%s",
                                         err[0] ? err : "The category could not be restored.");
                            }
                        }
                    } else {
                        if (cui_icon_button(ui, CUI_ICON_ARCHIVE, .size = CUI_SIZE_SM, .tooltip = "Archive category")) {
                            char err[PAGE_ERR_CAP] = { 0 };
                            if (category_service_set_archived(p->db, c->id, true, err, sizeof err) == REPO_OK) {
                                p->dirty = true;
                                cui_toast(ui, "Category archived", .tone = CUI_TONE_SUCCESS);
                            } else {
                                snprintf(p->notice, sizeof p->notice, "%s",
                                         err[0] ? err : "The category could not be archived.");
                            }
                        }
                    }
                    if (cui_icon_button(ui, CUI_ICON_TRASH_2, .size = CUI_SIZE_SM, .tooltip = "Delete category"))
                        open_delete(p, c);
                }
                cui_pop_id(ui);
            }
        }
    }
}

static void draw_list(cui_ctx *ui, categories_page *p) {
    if (p->category_count == 0) {
        cui_card(ui, .width = CUI_FILL, .height = CUI_FILL, .pad = 24) {
            if (cui_empty_state(ui, "No categories yet", .icon = CUI_ICON_TAG,
                                .description = "Add categories to group your income and expenses.",
                                .action = "New category"))
                open_new_form(p);
        }
        return;
    }
    draw_table(ui, p);
}

static void draw_form_dialog(cui_ctx *ui, categories_page *p) {
    cui_dialog(ui, p->form_editing ? "Edit category" : "New category", &p->form_open, .width = 420) {
        int name_flags = cui_input(ui, "cat-form-name", p->form_name, sizeof p->form_name, .label = "Name",
                                   .placeholder = "For example: Groceries", .autofocus = true,
                                   .error = (p->form_tried && name_is_blank(p->form_name)) ? "Enter a category name." : NULL);
        if (name_flags & CUI_CHANGED) p->form_error[0] = '\0';

        static const char *kind_items[] = { "Income", "Expense" };
        if (p->form_kind < 0 || p->form_kind > 1) p->form_kind = (int)CATEGORY_KIND_EXPENSE;
        cui_text(ui, "Kind", .size = 12, .color = CUI_COLOR_TEXT_SECONDARY);
        cui_segmented(ui, "cat-form-kind", kind_items, 2, &p->form_kind, .full_width = true);

        if (p->form_error[0]) cui_alert(ui, p->form_error, .tone = CUI_TONE_DANGER);

        cui_dialog_footer(ui) {
            if (cui_button(ui, "Cancel")) p->form_open = false;
            if (cui_button(ui, p->form_editing ? "Save changes" : "Add category", .variant = CUI_BUTTON_PRIMARY))
                save_form(ui, p);
        }
    }
}

static void draw_delete_dialog(cui_ctx *ui, categories_page *p) {
    cui_dialog(ui, "Delete category", &p->delete_open, .width = 440) {
        cui_text(ui, "This action cannot be undone.", .color = CUI_COLOR_TEXT_SECONDARY);
        char summary[160];
        snprintf(summary, sizeof summary, "Delete the category \"%s\"?", p->delete_name);
        cui_text(ui, summary, .font = CUI_FONT_MEDIUM);
        if (p->delete_error[0]) cui_alert(ui, p->delete_error, .tone = CUI_TONE_DANGER);
        cui_dialog_footer(ui) {
            if (cui_button(ui, "Cancel")) p->delete_open = false;
            if (p->delete_blocked) {
                if (cui_button(ui, "Archive category", .variant = CUI_BUTTON_PRIMARY)) {
                    char err[PAGE_ERR_CAP] = { 0 };
                    if (category_service_set_archived(p->db, p->delete_id, true, err, sizeof err) == REPO_OK) {
                        p->delete_open = false;
                        p->dirty = true;
                        cui_toast(ui, "Category archived", .tone = CUI_TONE_SUCCESS);
                    } else {
                        snprintf(p->delete_error, sizeof p->delete_error, "%s",
                                 err[0] ? err : "The category could not be archived.");
                    }
                }
            } else {
                if (cui_button(ui, "Delete", .variant = CUI_BUTTON_DANGER)) {
                    char err[PAGE_ERR_CAP] = { 0 };
                    repo_status st = category_service_delete(p->db, p->delete_id, err, sizeof err);
                    if (st == REPO_OK) {
                        p->delete_open = false;
                        p->dirty = true;
                        cui_toast(ui, "Category deleted", .tone = CUI_TONE_SUCCESS);
                    } else {
                        p->delete_blocked = st == REPO_ERR_CONFLICT;
                        snprintf(p->delete_error, sizeof p->delete_error, "%s",
                                 err[0] ? err : "The category could not be deleted.");
                    }
                }
            }
        }
    }
}

void categories_page_draw(cui_ctx *ui, categories_page *p, bool narrow) {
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
