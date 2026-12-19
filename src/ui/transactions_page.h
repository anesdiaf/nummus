#ifndef NUMMUS_TRANSACTIONS_PAGE_H
#define NUMMUS_TRANSACTIONS_PAGE_H

#include <cui/cui.h>

#include "database/database.h"

/* Transactions page: the list, search and filters, and the create, edit and
 * delete dialogs. All data access goes through the transaction service and
 * the account/category repositories; this module keeps no SQL. */

typedef struct tx_page tx_page;

/* Creates the page state and loads accounts, categories and transactions
 * from db. Returns NULL and writes err when memory is not available. Load
 * errors are shown inside the page and do not stop the app. */
tx_page *tx_page_create(database *db, char *err, size_t err_cap);

void tx_page_destroy(tx_page *page);

/* Reloads accounts, categories and transactions before the next draw. Call
 * it after another page changes accounts or categories. */
void tx_page_mark_dirty(tx_page *page);

/* Draws the page content inside the current container. */
void tx_page_draw(cui_ctx *ui, tx_page *page, bool narrow);

#endif /* NUMMUS_TRANSACTIONS_PAGE_H */
