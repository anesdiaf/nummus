#ifndef NUMMUS_ANALYTICS_PAGE_H
#define NUMMUS_ANALYTICS_PAGE_H

#include <cui/cui.h>

#include "database/database.h"

/* Analytics page: monthly and yearly summaries, category breakdowns, spending
 * trends, and period comparisons. All figures come from the transaction
 * service; this module keeps no SQL and no financial rules. */

typedef struct analytics_page analytics_page;

analytics_page *analytics_page_create(database *db, char *err, size_t err_cap);
void analytics_page_destroy(analytics_page *page);
void analytics_page_mark_dirty(analytics_page *page);
void analytics_page_draw(cui_ctx *ui, analytics_page *page, bool narrow);

#endif /* NUMMUS_ANALYTICS_PAGE_H */