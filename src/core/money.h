#ifndef NUMMUS_MONEY_H
#define NUMMUS_MONEY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Monetary values are integer minor units (see models.h). One transaction
 * amount must be positive and at most this value. The limit keeps realistic
 * balances far from the int64_t range; sums still use checked arithmetic. */
#define MONEY_AMOUNT_MAX ((int64_t)999999999999999LL)

/* Checked arithmetic in minor units. Each function returns true and writes
 * the result to *out. It returns false when the result would overflow
 * int64_t, and then leaves *out unchanged. */
bool money_add(int64_t a, int64_t b, int64_t *out);
bool money_sub(int64_t a, int64_t b, int64_t *out);

/* Parses a plain unsigned decimal integer (digits only, no sign, spaces or
 * separators) into integer minor units. Zero is allowed. Returns false for
 * empty text, any non-digit, or a value above MONEY_AMOUNT_MAX. */
bool money_parse_amount(const char *text, int64_t *out);

/* Display formatting only, never used for storage. Writes the amount with
 * thousands separators (for example "150,000" or "-2,500"). With show_sign
 * a positive amount gets a '+' prefix. Returns false and writes an empty
 * string when out is too small. */
bool money_format(int64_t amount, bool show_sign, char *out, size_t cap);

#endif /* NUMMUS_MONEY_H */
