#include "css/absolute.h"
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void valid(const char *text, int limit, int64_t numerator, int64_t denominator,
                  const char *tail) {
    const char *p = text;
    int64_t n = -1, d = -1;
    assert(sb_css_absolute(&p, limit, &n, &d));
    assert(n == numerator && d == denominator && !strcmp(p, tail));
    assert(d <= INT64_C(3175000) && n <= INT64_MAX / 400 &&
           d <= INT64_MAX / ((int64_t)INT_MAX * 100));
}
static void invalid(const char *text, int limit) {
    const char *p = text;
    int64_t n = 17, d = 19;
    assert(!sb_css_absolute(&p, limit, &n, &d));
    assert(p == text && n == 17 && d == 19);
}
int main(void) {
    valid("96px", INT_MAX, 96, 1, "");
    valid("1IN", INT_MAX, 96, 1, "");
    valid("2.54Cm", INT_MAX, 96, 1, "");
    valid("25.4mM", INT_MAX, 96, 1, "");
    valid("101.6Q", INT_MAX, 96, 1, "");
    valid("6pc", INT_MAX, 96, 1, "");
    valid("72PT", INT_MAX, 96, 1, "");
    valid(".5px rest", INT_MAX, 1, 2, " rest");
    valid("0.000001cm", INT_MAX, 3, 79375, "");
    valid("1.2345670000px;", INT_MAX, 1234567, 1000000, ";");
    valid("0px", 0, 0, 1, "");
    valid("2147483647px", INT_MAX, INT_MAX, 1, "");
    valid("2147483646.999999px", INT_MAX, INT64_C(2147483646999999), 1000000, "");
    valid("2272620000.123457Q", INT_MAX, INT64_C(6817860000370371), 3175000, "");
    valid("1pxsuffix", INT_MAX, 1, 1, "suffix");
    valid("0.01000000q", INT_MAX, 6, 635, "");
    valid(".000001Q", INT_MAX, 3, 3175000, "");
    invalid("-1px", INT_MAX); invalid("+1px", INT_MAX);
    invalid("1", INT_MAX); invalid("1em", INT_MAX); invalid("1 px", INT_MAX);
    invalid(".px", INT_MAX); invalid("1.px", INT_MAX); invalid("1e2px", INT_MAX);
    invalid("1.2345671px", INT_MAX); invalid("2.000001px", 2);
    invalid("2147483648px", INT_MAX);
    invalid("999999999999999999999999999999999999999999999999999999cm", INT_MAX);
    invalid("1px", -1);
    puts("absolute CSS length rationals passed");
    return 0;
}
