#ifndef NUMMUS_MODELS_H
#define NUMMUS_MODELS_H

#include <stdbool.h>
#include <stdint.h>

/* Fixed-size text fields, including the terminating NUL. */
#define ACCOUNT_NAME_MAX 64
#define CATEGORY_NAME_MAX 64
#define TRANSACTION_NOTE_MAX 256

/* Monetary amounts are always integer minor units, never floating point.
 * For the initial DZD setup one minor unit is one dinar (whole dinars).
 * The currency precision is a separate setting so other currencies stay
 * possible later. */

typedef enum account_type {
    ACCOUNT_TYPE_CASH = 0,
    ACCOUNT_TYPE_BANK = 1,
    ACCOUNT_TYPE_SAVINGS = 2
} account_type;

typedef struct account {
    int64_t id;
    char name[ACCOUNT_NAME_MAX];
    account_type type;
    int64_t initial_balance; /* minor units */
    bool archived;
} account;

typedef enum category_kind {
    CATEGORY_KIND_INCOME = 0,
    CATEGORY_KIND_EXPENSE = 1
} category_kind;

typedef struct category {
    int64_t id;
    char name[CATEGORY_NAME_MAX];
    category_kind kind;
    bool archived;
} category;

typedef enum transaction_type {
    TRANSACTION_TYPE_INCOME = 0,
    TRANSACTION_TYPE_EXPENSE = 1
} transaction_type;

/* category_id value that means "no category". Real ids start at 1. */
#define TRANSACTION_NO_CATEGORY ((int64_t)0)

typedef struct transaction {
    int64_t id;
    transaction_type type;
    int64_t amount;      /* positive, integer minor units */
    int64_t account_id;
    int64_t category_id; /* TRANSACTION_NO_CATEGORY when none */
    char date[11];       /* ISO 8601 local date: YYYY-MM-DD */
    char note[TRANSACTION_NOTE_MAX];
} transaction;

/* Movement of money between two accounts. Not income or expense. */
typedef struct transfer {
    int64_t id;
    int64_t from_account_id;
    int64_t to_account_id;
    int64_t amount; /* positive, integer minor units */
    char date[11];  /* ISO 8601 local date: YYYY-MM-DD */
    char note[TRANSACTION_NOTE_MAX];
} transfer;

/* Expense total for one category in a period (report row, not stored). */
typedef struct category_spending {
    int64_t category_id; /* TRANSACTION_NO_CATEGORY when the expenses have no category */
    int64_t amount;      /* total expense in minor units, always positive */
} category_spending;

/* Income and expense totals for one calendar month (report row, not stored). */
typedef struct month_totals {
    int year;   /* 1..9999 */
    int month;  /* 1..12 */
    int64_t income;
    int64_t expense;
} month_totals;

/* Income and expense totals for one day (report row, not stored). */
typedef struct day_totals {
    char date[11]; /* ISO date YYYY-MM-DD */
    int64_t income;
    int64_t expense;
} day_totals;

/* Balance of one account or of all accounts at the end of a day
 * (report row, not stored). */
typedef struct net_worth_point {
    char date[11]; /* ISO date YYYY-MM-DD */
    int64_t balance;
} net_worth_point;

/* A spending limit for one month, optionally scoped to one expense category.
 * category_id 0 means an overall budget for all expenses in that month. */
typedef struct budget {
    int64_t id;
    int year;          /* 1..9999 */
    int month;         /* 1..12 */
    int64_t category_id; /* 0 = overall (all expenses) */
    int64_t amount;    /* limit in minor units, positive */
} budget;

#define GOAL_NAME_MAX 80
#define GOAL_DESCRIPTION_MAX 256
#define GOAL_NOTE_MAX 256

typedef enum goal_status {
    GOAL_STATUS_ACTIVE = 0,
    GOAL_STATUS_COMPLETED = 1,
    GOAL_STATUS_PAUSED = 2,
    GOAL_STATUS_ARCHIVED = 3
} goal_status;

typedef enum goal_entry_kind {
    GOAL_ENTRY_CONTRIBUTION = 0,
    GOAL_ENTRY_WITHDRAWAL = 1
} goal_entry_kind;

/* Savings goal. Money is tracked as allocation records, not as account moves. */
typedef struct financial_goal {
    int64_t id;
    char name[GOAL_NAME_MAX];
    char description[GOAL_DESCRIPTION_MAX];
    int64_t target_amount; /* positive minor units */
    char currency[16];
    char target_date[11];  /* YYYY-MM-DD, or empty when none */
    goal_status status;
} financial_goal;

/* One dated contribution or withdrawal toward a goal. */
typedef struct goal_entry {
    int64_t id;
    int64_t goal_id;
    goal_entry_kind kind;
    int64_t amount; /* positive minor units */
    char date[11];  /* YYYY-MM-DD */
    char note[GOAL_NOTE_MAX];
} goal_entry;

#endif /* NUMMUS_MODELS_H */
