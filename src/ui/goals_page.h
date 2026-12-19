#ifndef NUMMUS_GOALS_PAGE_H
#define NUMMUS_GOALS_PAGE_H

#include <cui/cui.h>

#include "database/database.h"

typedef struct goals_page goals_page;

goals_page *goals_page_create(database *db, char *err, size_t err_cap);
void goals_page_destroy(goals_page *page);
void goals_page_mark_dirty(goals_page *page);
void goals_page_draw(cui_ctx *ui, goals_page *page, bool narrow);

#endif /* NUMMUS_GOALS_PAGE_H */