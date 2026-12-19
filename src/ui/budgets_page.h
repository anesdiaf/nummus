#ifndef NUMMUS_BUDGETS_PAGE_H
#define NUMMUS_BUDGETS_PAGE_H

#include <cui/cui.h>

#include "database/database.h"

/* Budgets page: monthly overall and category spending limits, with spent,
 * remaining, and progress. All data access goes through the budget service
 * and the transaction service; this module keeps no SQL. */

typedef struct budgets_page budgets_page;

budgets_page *budgets_page_create(database *db, char *err, size_t err_cap);
void budgets_page_destroy(budgets_page *page);
void budgets_page_mark_dirty(budgets_page *page);
void budgets_page_draw(cui_ctx *ui, budgets_page *page, bool narrow);

#endif /* NUMMUS_BUDGETS_PAGE_H */