#ifndef NUMMUS_DATE_H
#define NUMMUS_DATE_H

#include <stdbool.h>
#include <stddef.h>

/* True when text is a real calendar date in ISO form YYYY-MM-DD.
 * The year range is 0001..9999 and leap years follow the Gregorian rule. */
bool date_text_is_valid(const char *text);

/* Number of days in a month for a real year (1..9999) and month (1..12).
 * Returns 0 when the year or month is not valid. */
int date_days_in_month(int year, int month);

/* Writes the ISO date YYYY-MM-DD for a real year (1..9999), month (1..12),
 * and day. Returns false, and writes an empty string, when the date is not
 * real or the buffer is too small. */
bool date_make_text(int year, int month, int day, char *out, size_t cap);

/* Writes the next calendar day of an ISO date. Returns false, and writes an
 * empty string, when the date is not valid, it is 9999-12-31, or the buffer
 * is too small. */
bool date_next_day(const char *iso, char *out, size_t cap);

/* Period choices for reports such as the dashboard. */
typedef enum date_period_preset {
    DATE_PERIOD_THIS_MONTH = 0,
    DATE_PERIOD_LAST_MONTH,
    DATE_PERIOD_THIS_YEAR,
    DATE_PERIOD_ALL_TIME
} date_period_preset;

/* Writes the inclusive ISO date range (YYYY-MM-DD) for a preset, relative to
 * the given current year and month. ALL_TIME covers every valid date:
 * 0001-01-01..9999-12-31. Returns false, and writes empty strings, when the
 * year or month is not valid or the range does not fit in the buffers. */
bool date_period_range(date_period_preset preset, int year, int month,
                       char *from_out, size_t from_cap, char *to_out, size_t to_cap);

#endif /* NUMMUS_DATE_H */
