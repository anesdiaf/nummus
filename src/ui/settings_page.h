#ifndef NUMMUS_SETTINGS_PAGE_H
#define NUMMUS_SETTINGS_PAGE_H

#include <cui/cui.h>

#include "database/database.h"

typedef struct settings_page settings_page;

settings_page *settings_page_create(database *db, const char *db_path, char *err, size_t err_cap);
void settings_page_destroy(settings_page *page);
void settings_page_mark_dirty(settings_page *page);
void settings_page_draw(cui_ctx *ui, settings_page *page, bool narrow);

#endif /* NUMMUS_SETTINGS_PAGE_H */