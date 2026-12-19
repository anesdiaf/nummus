#ifndef NUMMUS_ACCOUNTS_PAGE_H
#define NUMMUS_ACCOUNTS_PAGE_H

#include <cui/cui.h>

#include "database/database.h"

/* Accounts page: the list with current balances, and the create, edit,
 * archive, restore, and delete workflows. All data access goes through the
 * account service and the transaction service; this module keeps no SQL. */

typedef struct accounts_page accounts_page;

/* Creates the page state. Returns NULL and writes err when memory is not
 * available. Load errors are shown inside the page and do not stop the app. */
accounts_page *accounts_page_create(database *db, char *err, size_t err_cap);

void accounts_page_destroy(accounts_page *page);

/* Reloads accounts and balances before the next draw. Call it after
 * transactions change, because balances depend on them. */
void accounts_page_mark_dirty(accounts_page *page);

/* Draws the page content inside the current container. */
void accounts_page_draw(cui_ctx *ui, accounts_page *page, bool narrow);

#endif /* NUMMUS_ACCOUNTS_PAGE_H */
