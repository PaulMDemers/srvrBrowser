#ifndef SRVR_BROWSER_CSS_ABSOLUTE_H
#define SRVR_BROWSER_CSS_ABSOLUTE_H
#include <stdint.h>

/* Read an unsigned decimal CSS absolute length and return exact CSS pixels.
 * Accept up to six fractional digits followed by any number of trailing zeroes.
 * On failure the cursor and outputs remain unchanged. The reduced denominator
 * is at most 3,175,000. With limit <= INT_MAX, both num * 400 and
 * INT_MAX * 100 * den fit in int64_t. */
int sb_css_absolute(const char **cursor, int limit, int64_t *num, int64_t *den);

#endif
