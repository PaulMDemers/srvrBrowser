#include "css/absolute.h"
#include <limits.h>
#include <stddef.h>
#include <stdint.h>

static int digit(char c) { return c >= '0' && c <= '9'; }
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c; }
static int64_t gcd(int64_t a, int64_t b) {
    while (b) { int64_t next = a % b; a = b; b = next; }
    return a;
}
int sb_css_absolute(const char **cursor, int limit, int64_t *num, int64_t *den) {
    if (!cursor || !*cursor || !num || !den || limit < 0) return 0;
    const char *p = *cursor;
    int digits = 0, places = 0;
    int64_t whole = 0, fraction = 0;
    /* The smallest supported unit is 120/127 px, so twice INT_MAX is
     * already larger than every representable in-range input magnitude. */
    const int64_t whole_limit = (int64_t)INT_MAX * 2;
    while (digit(*p)) {
        int d = *p++ - '0';
        if (whole > (whole_limit - d) / 10) return 0;
        whole = whole * 10 + d;
        digits = 1;
    }
    if (*p == '.') {
        ++p;
        if (!digit(*p)) return 0;
        while (digit(*p)) {
            int d = *p++ - '0';
            if (places < 6) { fraction = fraction * 10 + d; ++places; }
            else if (d) return 0;
            digits = 1;
        }
    }
    if (!digits) return 0;
    while (places < 6) { fraction *= 10; ++places; }
    int64_t unit_num, unit_den;
    if (lower(p[0]) == 'q') { unit_num = 120; unit_den = 127; ++p; }
    else if (p[0] && p[1]) {
        char a = lower(p[0]), b = lower(p[1]);
        if (a == 'p' && b == 'x') { unit_num = 1; unit_den = 1; }
        else if (a == 'i' && b == 'n') { unit_num = 96; unit_den = 1; }
        else if (a == 'c' && b == 'm') { unit_num = 4800; unit_den = 127; }
        else if (a == 'm' && b == 'm') { unit_num = 480; unit_den = 127; }
        else if (a == 'p' && b == 'c') { unit_num = 16; unit_den = 1; }
        else if (a == 'p' && b == 't') { unit_num = 4; unit_den = 3; }
        else return 0;
        p += 2;
    } else return 0;
    int64_t raw = whole * 1000000 + fraction, scale = 1000000;
    int64_t common = gcd(raw, scale);
    raw /= common; scale /= common;
    common = gcd(raw, unit_den);
    raw /= common; unit_den /= common;
    common = gcd(unit_num, scale);
    unit_num /= common; scale /= common;
    if (raw > INT64_MAX / unit_num) return 0;
    int64_t result = raw * unit_num, divisor = scale * unit_den;
    if (result / divisor > limit || (result / divisor == limit && result % divisor)) return 0;
    *num = result;
    *den = divisor;
    *cursor = p;
    return 1;
}
