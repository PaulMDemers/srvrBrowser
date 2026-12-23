#include "css/color.h"
#include <stddef.h>

/* Locale-independent CSS numbers; retain digits to reduce large angles before
 * they overflow. The bounded exponent also bounds work on absurd inputs. */
typedef struct {
    const char *digits, *end;
    int before, exponent, negative;
} number;
static int space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
static int digit(char c) { return c >= '0' && c <= '9'; }
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c; }
static int word(const char **cursor, const char *name) {
    const char *p = *cursor, *q = name;
    while (*q && lower(*p) == *q) { ++p; ++q; }
    if (*q) return 0;
    *cursor = p;
    return 1;
}
static int parse_number(const char **cursor, number *out) {
    const char *p = *cursor;
    int negative = 0, before = 0, digits = 0, exponent = 0;
    if (*p == '+' || *p == '-') negative = *p++ == '-';
    const char *start = p;
    while (digit(*p)) { if (before < 1000000) ++before; ++p; digits = 1; }
    if (*p == '.') {
        ++p;
        if (!digit(*p)) return 0;
        while (digit(*p)) { ++p; digits = 1; }
    }
    if (!digits) return 0;
    const char *end = p;
    if ((*p == 'e' || *p == 'E') && (digit(p[1]) ||
        ((p[1] == '+' || p[1] == '-') && digit(p[2])))) {
        ++p;
        int minus = 0;
        if (*p == '+' || *p == '-') minus = *p++ == '-';
        while (digit(*p)) {
            if (exponent < 10000) exponent = exponent * 10 + (*p - '0');
            ++p;
        }
        if (exponent > 512) return 0;
        if (minus) exponent = -exponent;
    }
    *out = (number){start, end, before, exponent, negative};
    *cursor = p;
    return 1;
}
/* Reduce the integer digits modulo period, then accumulate the fraction.
 * period=0 instead clamps a channel to a safe finite magnitude. */
static double magnitude(number n, double period) {
    int point = n.before + n.exponent, index = 0;
    double value = 0, fraction = 1;
    if (point < -320) return 0;
    for (int i = 0; i < -point; ++i) fraction /= 10;
    for (const char *p = n.digits; p < n.end; ++p) {
        if (*p == '.') continue;
        int d = *p - '0';
        if (index < point) {
            value = value * 10 + d;
            if (period) value -= (int)(value / period) * period;
            else if (value > 1e100) value = 1e100;
        } else {
            fraction /= 10;
            value += d * fraction;
            if (period && value >= period) value -= period;
        }
        ++index;
    }
    for (; index < point; ++index) {
        value *= 10;
        if (period) value -= (int)(value / period) * period;
        else if (value > 1e100) value = 1e100;
    }
    return value;
}
static int none(const char **p) {
    const char *q = *p;
    if (!word(&q, "none") || ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') ||
                              digit(*q) || *q == '_' || *q == '-')) return 0;
    *p = q;
    return 1;
}
static int hue(const char **cursor, double *out, int *missing) {
    const char *p = *cursor;
    if (none(&p)) { *out = 0; *missing = 1; *cursor = p; return 1; }
    number n;
    if (!parse_number(&p, &n)) return 0;
    double period = 360;
    if (word(&p, "deg")) period = 360;
    else if (word(&p, "grad")) period = 400;
    else if (word(&p, "turn")) period = 1;
    else if (word(&p, "rad")) period = 6.283185307179586476925286766559;
    double value = magnitude(n, period);
    if (n.negative && value) value = period - value;
    *out = value * 360 / period;
    *missing = 0;
    *cursor = p;
    return 1;
}
static int channel(const char **cursor, double *out, int *percent, int *missing) {
    const char *p = *cursor;
    if (none(&p)) { *out = 0; *percent = 0; *missing = 1; *cursor = p; return 1; }
    number n;
    if (!parse_number(&p, &n)) return 0;
    *percent = *p == '%';
    if (*percent) ++p;
    double value = magnitude(n, 0) / 100;
    *out = n.negative ? -value : value;
    *missing = 0;
    *cursor = p;
    return 1;
}
static void pure_hue(double h, double rgb[3]) {
    double sector = h / 60;
    int part = (int)sector;
    if (part >= 6) part = 0;
    double f = sector - (int)sector;
    double up = f, down = 1 - f;
    switch (part) {
    case 0: rgb[0] = 1; rgb[1] = up; rgb[2] = 0; break;
    case 1: rgb[0] = down; rgb[1] = 1; rgb[2] = 0; break;
    case 2: rgb[0] = 0; rgb[1] = 1; rgb[2] = up; break;
    case 3: rgb[0] = 0; rgb[1] = down; rgb[2] = 1; break;
    case 4: rgb[0] = up; rgb[1] = 0; rgb[2] = 1; break;
    default: rgb[0] = 1; rgb[1] = 0; rgb[2] = down; break;
    }
}
int sb_css_hue(const char *s, int allow_transparency, int *out) {
    const char *p = s;
    int is_hwb = 0;
    if (word(&p, "hwb")) is_hwb = 1;
    else if (!word(&p, "hsla") && !word(&p, "hsl")) return 0;
    if (*p++ != '(') return 0;
    while (space(*p)) ++p;
    double h, a, b;
    int missing_h, missing_a, missing_b, pa, pb;
    if (!hue(&p, &h, &missing_h)) return 0;
    int spaced = 0;
    while (space(*p)) { spaced = 1; ++p; }
    int comma = *p == ',';
    if (comma) ++p;
    else if (!spaced) return 0;
    if (comma && (is_hwb || missing_h)) return 0;
    while (space(*p)) ++p;
    if (!channel(&p, &a, &pa, &missing_a)) return 0;
    spaced = 0;
    while (space(*p)) { spaced = 1; ++p; }
    if (comma) { if (*p++ != ',') return 0; }
    else if (!spaced || *p == ',') return 0;
    while (space(*p)) ++p;
    if (!channel(&p, &b, &pb, &missing_b)) return 0;
    if (comma && (!pa || !pb || missing_a || missing_b)) return 0;
    double rgb[3];
    pure_hue(h, rgb);
    if (is_hwb) {
        if (a + b >= 1) rgb[0] = rgb[1] = rgb[2] = a / (a + b);
        else for (int i = 0; i < 3; ++i) rgb[i] = rgb[i] * (1 - a - b) + a;
    } else {
        if (a < 0) a = 0; /* CSS clamps negative HSL saturation. */
        double c = (1 - (b * 2 > 1 ? b * 2 - 1 : 1 - b * 2)) * a;
        double offset = b - c / 2;
        for (int i = 0; i < 3; ++i) rgb[i] = rgb[i] * c + offset;
    }
    int packed = 0;
    for (int i = 0; i < 3; ++i) {
        double v = rgb[i] < 0 ? 0 : rgb[i] > 1 ? 1 : rgb[i];
        /* Compensate for floating-point error at exact half-byte ties. */
        packed = (packed << 8) | (int)(v * 255 + 0.5 + 1e-10);
    }
    return sb_css_finish_color(p, comma, allow_transparency, packed, out);
}
