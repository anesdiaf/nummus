/* Repository tests. No CUI dependency: links only SQLite and the data modules.
 * Run from the build folder through ctest, or directly from anywhere; the test
 * database is a temporary file that is removed before and after the run. */
#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "database/database.h"
#include "repositories/account_repository.h"
#include "repositories/category_repository.h"
#include "repositories/transaction_repository.h"

#include <stdio.h>
#include <string.h>

#define TEST_DB "nummus_repo_test.db"

static int checks = 0;
static int failures = 0;

#define CHECK(cond, msg)                                        \
    do {                                                        \
        checks++;                                               \
        if (cond)                                               \
            printf("PASS: %s\n", msg);                          \
        else {                                                  \
            printf("FAIL: %s\n", msg);                          \
            failures++;                                         \
        }                                                       \
    } while (0)

static void remove_test_files(void) {
    remove(TEST_DB);
    remove("nummus_repo_test.db-wal");
    remove("nummus_repo_test.db-shm");
}

/* Prepares EXPLAIN QUERY PLAN and checks that some plan row names the index. */
static bool plan_uses_index(database *db, const char *sql, const char *index_name) {
    char full[600];
    int n = snprintf(full, sizeof full, "EXPLAIN QUERY PLAN %s", sql);
    if (n < 0 || (size_t)n >= sizeof full) return false;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, full, -1, &stmt, NULL) != SQLITE_OK) {
        printf("   plan error: %s\n", sqlite3_errmsg(db->handle));
        return false;
    }
    bool found = false;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *detail = (const char *)sqlite3_column_text(stmt, 3);
        printf("   plan: %s\n", detail ? detail : "(null)");
        if (detail && strstr(detail, index_name)) found = true;
    }
    sqlite3_finalize(stmt);
    return found;
}

int main(void) {
    char err[256] = { 0 };
    database *db = NULL;

    remove_test_files();

    db_status dst = db_open(TEST_DB, &db, err, sizeof err);
    CHECK(dst == DB_OK && db != NULL, "open temporary test database");
    if (!db) {
        printf("cannot continue without a database: %s\n", err);
        return 1;
    }
    CHECK(db_foreign_keys_enabled(db), "foreign keys enabled on test database");
    CHECK(db_schema_version(db) == 7, "schema version is 7");

    /* --- seed data ------------------------------------------------------- */
    account *accounts = NULL;
    int account_count = 0;
    CHECK(account_list(db, &accounts, &account_count, err, sizeof err) == REPO_OK, "list accounts after seed");
    CHECK(account_count == 1 && accounts && strcmp(accounts[0].name, "Cash") == 0 &&
              accounts[0].type == ACCOUNT_TYPE_CASH && accounts[0].initial_balance == 0,
          "default Cash account seeded");
    int64_t cash_id = accounts ? accounts[0].id : 0;
    account_list_free(accounts);
    accounts = NULL;

    category *cats = NULL;
    int cat_count = 0;
    CHECK(category_list(db, &cats, &cat_count, err, sizeof err) == REPO_OK, "list categories after seed");
    CHECK(cat_count == 13, "13 default categories seeded");
    int64_t salary_id = 0, food_id = 0;
    for (int i = 0; i < cat_count; i++) {
        if (strcmp(cats[i].name, "Salary") == 0 && cats[i].kind == CATEGORY_KIND_INCOME) salary_id = cats[i].id;
        if (strcmp(cats[i].name, "Food") == 0 && cats[i].kind == CATEGORY_KIND_EXPENSE) food_id = cats[i].id;
    }
    CHECK(salary_id > 0 && food_id > 0, "seeded Salary and Food categories found");
    category_list_free(cats);
    cats = NULL;

    /* --- accounts: create, read, update, delete, constraints ------------- */
    account bank = { 0 };
    snprintf(bank.name, sizeof bank.name, "Bank");
    bank.type = ACCOUNT_TYPE_BANK;
    bank.initial_balance = 250000;
    int64_t bank_id = 0;
    CHECK(account_create(db, &bank, &bank_id, err, sizeof err) == REPO_OK && bank_id > 0, "create account");

    account dup = bank;
    snprintf(dup.name, sizeof dup.name, "bank");
    CHECK(account_create(db, &dup, NULL, err, sizeof err) == REPO_ERR_CONFLICT, "duplicate account name rejected (case-insensitive)");

    account bad_acc = bank;
    bad_acc.name[0] = '\0';
    CHECK(account_create(db, &bad_acc, NULL, err, sizeof err) == REPO_ERR_INVALID, "empty account name rejected");
    snprintf(bad_acc.name, sizeof bad_acc.name, "   ");
    CHECK(account_create(db, &bad_acc, NULL, err, sizeof err) == REPO_ERR_INVALID, "blank account name rejected");

    account got;
    CHECK(account_get(db, bank_id, &got, err, sizeof err) == REPO_OK && strcmp(got.name, "Bank") == 0 &&
              got.type == ACCOUNT_TYPE_BANK && got.initial_balance == 250000 && !got.archived,
          "read account back");
    CHECK(account_get(db, 999999, &got, err, sizeof err) == REPO_ERR_NOT_FOUND, "missing account returns not found");

    got.type = ACCOUNT_TYPE_SAVINGS;
    got.initial_balance = 300000;
    got.archived = true;
    snprintf(got.name, sizeof got.name, "Main Bank");
    CHECK(account_update(db, &got, err, sizeof err) == REPO_OK, "update account");
    account after;
    CHECK(account_get(db, bank_id, &after, err, sizeof err) == REPO_OK && strcmp(after.name, "Main Bank") == 0 &&
              after.type == ACCOUNT_TYPE_SAVINGS && after.initial_balance == 300000 && after.archived,
          "account update persisted");

    account ghost = got;
    ghost.id = 888888;
    CHECK(account_update(db, &ghost, err, sizeof err) == REPO_ERR_NOT_FOUND, "update missing account fails");

    account temp = { 0 };
    snprintf(temp.name, sizeof temp.name, "Temp Account");
    temp.type = ACCOUNT_TYPE_CASH;
    int64_t temp_id = 0;
    CHECK(account_create(db, &temp, &temp_id, err, sizeof err) == REPO_OK, "create temp account");
    CHECK(account_delete(db, temp_id, err, sizeof err) == REPO_OK, "delete temp account");
    CHECK(account_get(db, temp_id, &got, err, sizeof err) == REPO_ERR_NOT_FOUND, "deleted account gone");
    CHECK(account_delete(db, temp_id, err, sizeof err) == REPO_ERR_NOT_FOUND, "delete missing account fails");

    /* --- categories: create, read, update, delete, constraints ----------- */
    category bonus = { 0 };
    snprintf(bonus.name, sizeof bonus.name, "Bonus");
    bonus.kind = CATEGORY_KIND_INCOME;
    int64_t bonus_id = 0;
    CHECK(category_create(db, &bonus, &bonus_id, err, sizeof err) == REPO_OK && bonus_id > 0, "create category");

    category bonus_dup = bonus;
    snprintf(bonus_dup.name, sizeof bonus_dup.name, "bonus");
    CHECK(category_create(db, &bonus_dup, NULL, err, sizeof err) == REPO_ERR_CONFLICT,
          "duplicate category name in same kind rejected (case-insensitive)");

    category other_income = { 0 };
    snprintf(other_income.name, sizeof other_income.name, "Other");
    other_income.kind = CATEGORY_KIND_INCOME;
    int64_t other_income_id = 0;
    CHECK(category_create(db, &other_income, &other_income_id, err, sizeof err) == REPO_OK,
          "same category name allowed in a different kind");

    category cbad = bonus;
    cbad.name[0] = '\0';
    CHECK(category_create(db, &cbad, NULL, err, sizeof err) == REPO_ERR_INVALID, "empty category name rejected");

    category cgot;
    CHECK(category_get(db, bonus_id, &cgot, err, sizeof err) == REPO_OK && strcmp(cgot.name, "Bonus") == 0 &&
              cgot.kind == CATEGORY_KIND_INCOME,
          "read category back");
    snprintf(cgot.name, sizeof cgot.name, "Bonus Pay");
    cgot.archived = true;
    CHECK(category_update(db, &cgot, err, sizeof err) == REPO_OK, "update category");
    category cafter;
    CHECK(category_get(db, bonus_id, &cafter, err, sizeof err) == REPO_OK && strcmp(cafter.name, "Bonus Pay") == 0 &&
              cafter.archived,
          "category update persisted");
    CHECK(category_delete(db, other_income_id, err, sizeof err) == REPO_OK, "delete unreferenced category");
    CHECK(category_get(db, other_income_id, &cafter, err, sizeof err) == REPO_ERR_NOT_FOUND, "deleted category gone");
    CHECK(category_delete(db, other_income_id, err, sizeof err) == REPO_ERR_NOT_FOUND, "delete missing category fails");

    /* --- transactions: create, read, update, delete, constraints --------- */
    transaction t = { 0 };
    t.type = TRANSACTION_TYPE_INCOME;
    t.amount = 150000;
    t.account_id = cash_id;
    t.category_id = salary_id;
    snprintf(t.date, sizeof t.date, "2026-12-01");
    snprintf(t.note, sizeof t.note, "December salary");
    int64_t t1_id = 0;
    CHECK(transaction_create(db, &t, &t1_id, err, sizeof err) == REPO_OK && t1_id > 0, "create transaction");

    transaction tgot;
    CHECK(transaction_get(db, t1_id, &tgot, err, sizeof err) == REPO_OK &&
              tgot.type == TRANSACTION_TYPE_INCOME && tgot.amount == 150000 && tgot.account_id == cash_id &&
              tgot.category_id == salary_id && strcmp(tgot.date, "2026-12-01") == 0 &&
              strcmp(tgot.note, "December salary") == 0,
          "read transaction back");

    transaction t2 = { 0 };
    t2.type = TRANSACTION_TYPE_EXPENSE;
    t2.amount = 2500;
    t2.account_id = cash_id;
    t2.category_id = TRANSACTION_NO_CATEGORY;
    snprintf(t2.date, sizeof t2.date, "2026-12-02");
    snprintf(t2.note, sizeof t2.note, "Bread");
    int64_t t2_id = 0;
    CHECK(transaction_create(db, &t2, &t2_id, err, sizeof err) == REPO_OK, "create expense without category");
    CHECK(transaction_get(db, t2_id, &tgot, err, sizeof err) == REPO_OK &&
              tgot.category_id == TRANSACTION_NO_CATEGORY && tgot.type == TRANSACTION_TYPE_EXPENSE,
          "transaction without category reads back with no category");

    transaction bad = t;
    bad.amount = 0;
    CHECK(transaction_create(db, &bad, NULL, err, sizeof err) == REPO_ERR_INVALID, "zero amount rejected");
    bad.amount = -5;
    CHECK(transaction_create(db, &bad, NULL, err, sizeof err) == REPO_ERR_INVALID, "negative amount rejected");
    bad = t;
    bad.account_id = 999999;
    CHECK(transaction_create(db, &bad, NULL, err, sizeof err) == REPO_ERR_REFERENCE, "missing account reference rejected");
    bad = t;
    bad.category_id = 999999;
    CHECK(transaction_create(db, &bad, NULL, err, sizeof err) == REPO_ERR_REFERENCE, "missing category reference rejected");
    bad = t;
    snprintf(bad.date, sizeof bad.date, "2026-13-40");
    CHECK(transaction_create(db, &bad, NULL, err, sizeof err) == REPO_ERR_INVALID, "impossible date rejected");
    bad = t;
    snprintf(bad.date, sizeof bad.date, "12/01/2026");
    CHECK(transaction_create(db, &bad, NULL, err, sizeof err) == REPO_ERR_INVALID, "wrong date format rejected");
    bad = t;
    bad.type = (transaction_type)7;
    CHECK(transaction_create(db, &bad, NULL, err, sizeof err) == REPO_ERR_INVALID, "invalid transaction type rejected");

    CHECK(transaction_get(db, t1_id, &tgot, err, sizeof err) == REPO_OK, "read transaction again before update");
    tgot.amount = 175000;
    tgot.type = TRANSACTION_TYPE_EXPENSE;
    tgot.category_id = food_id;
    snprintf(tgot.date, sizeof tgot.date, "2026-12-03");
    snprintf(tgot.note, sizeof tgot.note, "Updated note");
    CHECK(transaction_update(db, &tgot, err, sizeof err) == REPO_OK, "update transaction");
    transaction tafter;
    CHECK(transaction_get(db, t1_id, &tafter, err, sizeof err) == REPO_OK && tafter.amount == 175000 &&
              tafter.type == TRANSACTION_TYPE_EXPENSE && tafter.category_id == food_id &&
              strcmp(tafter.date, "2026-12-03") == 0 && strcmp(tafter.note, "Updated note") == 0,
          "transaction update persisted");
    transaction tghost = tafter;
    tghost.id = 777777;
    CHECK(transaction_update(db, &tghost, err, sizeof err) == REPO_ERR_NOT_FOUND, "update missing transaction fails");

    CHECK(account_delete(db, cash_id, err, sizeof err) == REPO_ERR_CONFLICT, "account in use cannot be deleted");
    CHECK(category_delete(db, food_id, err, sizeof err) == REPO_ERR_CONFLICT, "category in use cannot be deleted");
    CHECK(transaction_get(db, t1_id, &tafter, err, sizeof err) == REPO_OK, "transaction survives blocked deletes");

    transaction t3 = { 0 };
    t3.type = TRANSACTION_TYPE_INCOME;
    t3.amount = 5000;
    t3.account_id = cash_id;
    t3.category_id = salary_id;
    snprintf(t3.date, sizeof t3.date, "2026-12-10");
    snprintf(t3.note, sizeof t3.note, "Gift");
    int64_t t3_id = 0;
    CHECK(transaction_create(db, &t3, &t3_id, err, sizeof err) == REPO_OK, "create third transaction");

    transaction *txs = NULL;
    int txs_count = 0;
    CHECK(transaction_list(db, &txs, &txs_count, err, sizeof err) == REPO_OK && txs_count == 3, "list transactions");
    CHECK(txs && txs[0].id == t3_id && txs[1].id == t1_id && txs[2].id == t2_id,
          "transactions sorted newest date first");
    transaction_list_free(txs);
    txs = NULL;

    CHECK(transaction_delete(db, t2_id, err, sizeof err) == REPO_OK, "delete transaction");
    CHECK(transaction_get(db, t2_id, &tafter, err, sizeof err) == REPO_ERR_NOT_FOUND, "deleted transaction gone");
    CHECK(transaction_delete(db, t2_id, err, sizeof err) == REPO_ERR_NOT_FOUND, "delete missing transaction fails");
    CHECK(category_delete(db, bonus_id, err, sizeof err) == REPO_OK, "delete unreferenced category after transactions");
    CHECK(account_delete(db, bank_id, err, sizeof err) == REPO_OK, "delete unreferenced account");

    /* --- query plans use the planned indexes ------------------------------ */
    printf("-- query plans --\n");
    CHECK(plan_uses_index(db,
                          "SELECT id FROM transactions ORDER BY date DESC, id DESC;",
                          "idx_transactions_date"),
          "transaction list query uses idx_transactions_date");
    CHECK(plan_uses_index(db,
                          "SELECT id FROM transactions WHERE account_id = 1 ORDER BY date DESC, id DESC LIMIT 50;",
                          "idx_transactions_account_date"),
          "account/date query uses idx_transactions_account_date");
    CHECK(plan_uses_index(db,
                          "SELECT id FROM transactions WHERE category_id = 1 AND date >= '2026-01-01' AND date < '2027-01-01';",
                          "idx_transactions_category_date"),
          "category/date query uses idx_transactions_category_date");
    CHECK(plan_uses_index(db,
                          "SELECT id FROM transactions WHERE type = 1 AND date >= '2026-01-01' AND date < '2027-01-01';",
                          "idx_transactions_type_date"),
          "type/date query uses idx_transactions_type_date");
    CHECK(plan_uses_index(db,
                          "SELECT type, COALESCE(SUM(amount), 0) FROM transactions WHERE account_id = 1 GROUP BY type;",
                          "idx_transactions_account_date"),
          "account totals query uses idx_transactions_account_date");
    CHECK(plan_uses_index(db,
                          "SELECT type, COALESCE(SUM(amount), 0) FROM transactions "
                          "WHERE date >= '2026-01-01' AND date <= '2026-12-31' GROUP BY type;",
                          "idx_transactions_date"),
          "period totals query uses idx_transactions_date");

    /* --- reopen: schema stays, seed is not duplicated --------------------- */
    db_close(db);
    db = NULL;
    err[0] = '\0';
    dst = db_open(TEST_DB, &db, err, sizeof err);
    CHECK(dst == DB_OK && db != NULL, "reopen test database");
    if (db) {
        CHECK(db_schema_version(db) == 7, "schema version stays 7 after reopen");
        account *a2 = NULL;
        int ac2 = 0;
        CHECK(account_list(db, &a2, &ac2, err, sizeof err) == REPO_OK && ac2 == 1, "account seed not duplicated on reopen");
        account_list_free(a2);
        category *c2 = NULL;
        int cc2 = 0;
        CHECK(category_list(db, &c2, &cc2, err, sizeof err) == REPO_OK && cc2 == 13,
              "category seed not duplicated on reopen");
        category_list_free(c2);
        db_close(db);
    }

    remove_test_files();
    printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "ALL PASSED", checks, failures);
    return failures ? 1 : 0;
}
