#include "core/money.h"

#include <limits.h>

bool money_add(int64_t a, int64_t b, int64_t *out) {
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) return false;
    *out = a + b;
    return true;
}

bool money_sub(int64_t a, int64_t b, int64_t *out) {
    if ((b < 0 && a > INT64_MAX + b) || (b > 0 && a < INT64_MIN + b)) return false;
    *out = a - b;
    return true;
}

bool money_parse_amount(const char *text, int64_t *out) {
    if (!text || !text[0] || !out) return false;
    int64_t value = 0;
    for (const char *p = text; *p; p++) {
        if (*p < '0' || *p > '9') return false;
        int digit = *p - '0';
        if (value > (MONEY_AMOUNT_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    *out = value;
    return true;
}

bool money_format(int64_t amount, bool show_sign, char *out, size_t cap) {
    if (!out || cap == 0) return false;
    bool negative = amount < 0;
    /* Work on the unsigned magnitude so INT64_MIN does not overflow. */
    uint64_t mag = negative ? (uint64_t)(-(amount + 1)) + 1u : (uint64_t)amount;

    char digits[32];
    int len = 0, since_comma = 0;
    if (mag == 0) digits[len++] = '0';
    while (mag > 0) {
        if (since_comma == 3) {
            digits[len++] = ',';
            since_comma = 0;
        }
        digits[len++] = (char)('0' + (int)(mag % 10u));
        mag /= 10u;
        since_comma++;
    }

    char sign = negative ? '-' : (show_sign && amount > 0 ? '+' : 0);
    size_t need = (size_t)len + (sign ? 1u : 0u) + 1u;
    if (need > cap) {
        out[0] = '\0';
        return false;
    }
    size_t pos = 0;
    if (sign) out[pos++] = sign;
    for (int i = len - 1; i >= 0; i--) out[pos++] = digits[i];
    out[pos] = '\0';
    return true;
}
