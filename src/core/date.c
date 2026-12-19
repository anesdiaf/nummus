#include "core/date.h"

#include <stdio.h>
#include <string.h>

static const int days_in_month[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

static bool is_leap_year(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int date_days_in_month(int year, int month) {
    if (year < 1 || year > 9999 || month < 1 || month > 12) return 0;
    if (month == 2 && is_leap_year(year)) return 29;
    return days_in_month[month - 1];
}

bool date_text_is_valid(const char *text) {
    if (!text || strlen(text) != 10) return false;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) {
            if (text[i] != '-') return false;
        } else if (text[i] < '0' || text[i] > '9') {
            return false;
        }
    }
    int year = (text[0] - '0') * 1000 + (text[1] - '0') * 100 + (text[2] - '0') * 10 + (text[3] - '0');
    int month = (text[5] - '0') * 10 + (text[6] - '0');
    int day = (text[8] - '0') * 10 + (text[9] - '0');
    if (year < 1 || month < 1 || month > 12 || day < 1) return false;
    return day <= date_days_in_month(year, month);
}

static bool write_range(char *from_out, size_t from_cap, char *to_out, size_t to_cap,
                        int from_year, int from_month, int from_day,
                        int to_year, int to_month, int to_day) {
    int n1 = snprintf(from_out, from_cap, "%04d-%02d-%02d", from_year, from_month, from_day);
    int n2 = snprintf(to_out, to_cap, "%04d-%02d-%02d", to_year, to_month, to_day);
    return n1 >= 0 && (size_t)n1 < from_cap && n2 >= 0 && (size_t)n2 < to_cap;
}

bool date_make_text(int year, int month, int day, char *out, size_t cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    int days = date_days_in_month(year, month);
    if (days == 0 || day < 1 || day > days) return false;
    int n = snprintf(out, cap, "%04d-%02d-%02d", year, month, day);
    return n >= 0 && (size_t)n < cap;
}

bool date_next_day(const char *iso, char *out, size_t cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    if (!date_text_is_valid(iso)) return false;
    int year = (iso[0] - '0') * 1000 + (iso[1] - '0') * 100 + (iso[2] - '0') * 10 + (iso[3] - '0');
    int month = (iso[5] - '0') * 10 + (iso[6] - '0');
    int day = (iso[8] - '0') * 10 + (iso[9] - '0');
    day++;
    if (day > date_days_in_month(year, month)) {
        day = 1;
        month++;
        if (month > 12) {
            month = 1;
            year++;
        }
    }
    if (year > 9999) return false;
    return date_make_text(year, month, day, out, cap);
}

bool date_period_range(date_period_preset preset, int year, int month,
                       char *from_out, size_t from_cap, char *to_out, size_t to_cap) {
    if (!from_out || !to_out || from_cap == 0 || to_cap == 0) return false;
    from_out[0] = '\0';
    to_out[0] = '\0';

    int fy = 0, fm = 0, fd = 0, ty = 0, tm = 0, td = 0;
    switch (preset) {
    case DATE_PERIOD_THIS_MONTH:
        if (month < 1 || month > 12 || year < 1 || year > 9999) return false;
        fy = year; fm = month; fd = 1;
        ty = year; tm = month; td = date_days_in_month(year, month);
        break;
    case DATE_PERIOD_LAST_MONTH:
        if (month < 1 || month > 12 || year < 1 || year > 9999) return false;
        if (month == 1) {
            fy = year - 1;
            fm = 12;
        } else {
            fy = year;
            fm = month - 1;
        }
        if (fy < 1) return false;
        fd = 1;
        ty = fy; tm = fm; td = date_days_in_month(fy, fm);
        break;
    case DATE_PERIOD_THIS_YEAR:
        if (year < 1 || year > 9999) return false;
        fy = year; fm = 1; fd = 1;
        ty = year; tm = 12; td = 31;
        break;
    case DATE_PERIOD_ALL_TIME:
        fy = 1; fm = 1; fd = 1;
        ty = 9999; tm = 12; td = 31;
        break;
    default:
        return false;
    }
    return write_range(from_out, from_cap, to_out, to_cap, fy, fm, fd, ty, tm, td);
}
