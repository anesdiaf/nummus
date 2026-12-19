#include "services/category_service.h"

#include "repositories/category_repository.h"

#include <string.h>

/* Validates the fields that do not need the database. */
static repo_status validate_input(const category *in, char *err, size_t err_cap) {
    bool has_text = false;
    bool terminated = false;
    for (int i = 0; i < CATEGORY_NAME_MAX; i++) {
        if (in->name[i] == '\0') {
            terminated = true;
            break;
        }
        if (in->name[i] != ' ' && in->name[i] != '\t') has_text = true;
    }
    if (!terminated) {
        repo_set_error(err, err_cap, "The category name is too long (maximum %d characters).", CATEGORY_NAME_MAX - 1);
        return REPO_ERR_INVALID;
    }
    if (!has_text) {
        repo_set_error(err, err_cap, "Enter a category name.");
        return REPO_ERR_INVALID;
    }
    if ((int)in->kind != (int)CATEGORY_KIND_INCOME && (int)in->kind != (int)CATEGORY_KIND_EXPENSE) {
        repo_set_error(err, err_cap, "The category kind is not valid.");
        return REPO_ERR_INVALID;
    }
    return REPO_OK;
}

repo_status category_service_create(database *db, const category *in, int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    repo_status st = validate_input(in, err, err_cap);
    if (st != REPO_OK) return st;
    return category_create(db, in, out_id, err, err_cap);
}

repo_status category_service_update(database *db, const category *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (in->id <= 0) {
        repo_set_error(err, err_cap, "Category not found.");
        return REPO_ERR_NOT_FOUND;
    }
    repo_status st = validate_input(in, err, err_cap);
    if (st != REPO_OK) return st;

    category existing;
    st = category_get(db, in->id, &existing, err, err_cap);
    if (st != REPO_OK) return st;

    if (existing.kind != in->kind) {
        int used = 0;
        st = category_transaction_count(db, in->id, &used, err, err_cap);
        if (st != REPO_OK) return st;
        if (used > 0) {
            repo_set_error(err, err_cap,
                           "This category is used by %d transaction%s, so its kind cannot change. "
                           "Create a new category instead.",
                           used, used == 1 ? "" : "s");
            return REPO_ERR_CONFLICT;
        }
    }
    return category_update(db, in, err, err_cap);
}

repo_status category_service_set_archived(database *db, int64_t id, bool archived, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (id <= 0) {
        repo_set_error(err, err_cap, "Category not found.");
        return REPO_ERR_NOT_FOUND;
    }
    category cat;
    repo_status st = category_get(db, id, &cat, err, err_cap);
    if (st != REPO_OK) return st;
    if (cat.archived == archived) return REPO_OK;
    cat.archived = archived;
    return category_update(db, &cat, err, err_cap);
}

repo_status category_service_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (id <= 0) {
        repo_set_error(err, err_cap, "Category not found.");
        return REPO_ERR_NOT_FOUND;
    }
    int used = 0;
    repo_status st = category_transaction_count(db, id, &used, err, err_cap);
    if (st != REPO_OK) return st;
    if (used > 0) {
        repo_set_error(err, err_cap,
                       "This category is used by %d transaction%s and cannot be deleted. Archive it instead.", used,
                       used == 1 ? "" : "s");
        return REPO_ERR_CONFLICT;
    }
    return category_delete(db, id, err, err_cap);
}

repo_status category_service_list(database *db, category **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    return category_list(db, out, count, err, err_cap);
}
