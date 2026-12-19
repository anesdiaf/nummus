#ifndef NUMMUS_DASHBOARD_PAGE_H
#define NUMMUS_DASHBOARD_PAGE_H

#include <cui/cui.h>

#include "database/database.h"

/* Dashboard page: total balance, period income, expenses, and net cash flow,
 * spending by category, and recent transactions. All figures come from the
 * transaction service; this module keeps no SQL and no financial rules. */

typedef struct dashboard_page dashboard_page;

/* Creates the page state. Returns NULL and writes err when memory is not
 * available. Load errors are shown inside the page and do not stop the app. */
dashboard_page *dashboard_page_create(database *db, char *err, size_t err_cap);

void dashboard_page_destroy(dashboard_page *page);

/* Reloads all figures before the next draw. Call it after transactions,
 * accounts, or categories change. */
void dashboard_page_mark_dirty(dashboard_page *page);

/* Draws the page content inside the current container. */
void dashboard_page_draw(cui_ctx *ui, dashboard_page *page, bool narrow);

#endif /* NUMMUS_DASHBOARD_PAGE_H */
