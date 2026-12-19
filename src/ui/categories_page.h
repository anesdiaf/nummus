#ifndef NUMMUS_CATEGORIES_PAGE_H
#define NUMMUS_CATEGORIES_PAGE_H

#include <cui/cui.h>

#include "database/database.h"

/* Categories page: the list and the create, edit, archive, restore, and
 * delete workflows. All data access goes through the category service;
 * this module keeps no SQL. */

typedef struct categories_page categories_page;

/* Creates the page state. Returns NULL and writes err when memory is not
 * available. Load errors are shown inside the page and do not stop the app. */
categories_page *categories_page_create(database *db, char *err, size_t err_cap);

void categories_page_destroy(categories_page *page);

/* Reloads categories before the next draw. */
void categories_page_mark_dirty(categories_page *page);

/* Draws the page content inside the current container. */
void categories_page_draw(cui_ctx *ui, categories_page *page, bool narrow);

#endif /* NUMMUS_CATEGORIES_PAGE_H */
