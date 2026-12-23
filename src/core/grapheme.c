#include "grapheme.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>

/* Unicode 16 UAX #29 revision 45, extended grapheme rules GB1–GB999:
 * https://www.unicode.org/reports/tr29/tr29-45.html */
/* Low byte is the Grapheme_Cluster_Break value; remaining bits are independent
 * Indic_Conjunct_Break and Extended_Pictographic properties. */
enum {
    GCB_OTHER = 0, GCB_CR, GCB_LF, GCB_CONTROL, GCB_EXTEND, GCB_ZWJ,
    GCB_REGIONAL_INDICATOR, GCB_PREPEND, GCB_SPACINGMARK,
    GCB_L, GCB_V, GCB_T, GCB_LV, GCB_LVT,
    GCB_MASK = 0xff,
    INCB_CONSONANT = 1 << 8, INCB_EXTEND = 1 << 9, INCB_LINKER = 1 << 10,
    EXTENDED_PICTOGRAPHIC = 1 << 11
};

typedef struct {
    uint32_t first, last;
    unsigned properties;
} grapheme_range;

static const grapheme_range ranges[] = {
#include "grapheme.inc"
};

static unsigned properties(uint32_t codepoint) {
    /* Unicode 16 assigns no relevant properties to printable ASCII. */
    if (codepoint >= 0x20 && codepoint <= 0x7e) return GCB_OTHER;
    if (codepoint >= 0xac00 && codepoint <= 0xd7a3)
        return (codepoint - 0xac00) % 28 ? GCB_LVT : GCB_LV;
    size_t lo = 0, hi = sizeof ranges / sizeof ranges[0];
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (codepoint < ranges[mid].first) hi = mid;
        else if (codepoint > ranges[mid].last) lo = mid + 1;
        else return ranges[mid].properties;
    }
    return GCB_OTHER;
}

static int decode(const unsigned char *text, size_t length, size_t *position,
                  uint32_t *codepoint) {
    size_t i = *position, count;
    uint32_t value, minimum;
    unsigned char c = text[i++];
    if (c < 0x80) {
        *codepoint = c; *position = i;
        return 0;
    }
    if (c >= 0xc2 && c <= 0xdf) { count = 1; value = c & 0x1f; minimum = 0x80; }
    else if (c >= 0xe0 && c <= 0xef) { count = 2; value = c & 0x0f; minimum = 0x800; }
    else if (c >= 0xf0 && c <= 0xf4) { count = 3; value = c & 7; minimum = 0x10000; }
    else return -1;
    if (count > length - i) return -1;
    while (count--) {
        c = text[i++];
        if ((c & 0xc0) != 0x80) return -1;
        value = (value << 6) | (c & 0x3f);
    }
    if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
        return -1;
    *codepoint = value; *position = i;
    return 0;
}

static int control(unsigned gcb) {
    return gcb == GCB_CONTROL || gcb == GCB_CR || gcb == GCB_LF;
}

int sb_grapheme_boundaries(const char *text, size_t length, unsigned char *boundaries) {
    size_t position = 0;
    unsigned previous = GCB_OTHER, ri_odd = 0;
    /* indic: 1 after consonant, 2 after consonant plus linker.
     * emoji: 1 after pictograph plus extensions, 2 after its ZWJ. */
    unsigned indic = 0, emoji = 0;
    int first = 1;
    /* Match sb_ct_boundaries: NULL is valid only for empty input. */
    if ((!text && length) || !boundaries || length > (size_t)LONG_MAX || length == SIZE_MAX)
        return -1;
    memset(boundaries, 0, length + 1);
    boundaries[0] = 1;
    while (position < length) {
        size_t start = position;
        uint32_t cp;
        if (decode((const unsigned char *)text, length, &position, &cp)) return -1;
        unsigned prop = properties(cp), current = prop & GCB_MASK;
        int should_break = !first;
        if (!first) {
            if (previous == GCB_CR && current == GCB_LF) should_break = 0;
            else if (control(previous) || control(current)) should_break = 1;
            else if (previous == GCB_L && (current == GCB_L || current == GCB_V ||
                     current == GCB_LV || current == GCB_LVT)) should_break = 0;
            else if ((previous == GCB_LV || previous == GCB_V) &&
                     (current == GCB_V || current == GCB_T)) should_break = 0;
            else if ((previous == GCB_LVT || previous == GCB_T) && current == GCB_T)
                should_break = 0;
            else if (current == GCB_EXTEND || current == GCB_ZWJ || current == GCB_SPACINGMARK)
                should_break = 0;
            else if (previous == GCB_PREPEND) should_break = 0;
            else if ((prop & INCB_CONSONANT) && indic == 2) should_break = 0;
            else if ((prop & EXTENDED_PICTOGRAPHIC) && emoji == 2) should_break = 0;
            else if (previous == GCB_REGIONAL_INDICATOR &&
                     current == GCB_REGIONAL_INDICATOR && ri_odd) should_break = 0;
        }
        if (should_break) boundaries[start] = 1;

        if (prop & INCB_CONSONANT) indic = 1;
        else if (prop & INCB_LINKER) { if (indic) indic = 2; }
        else if (!(prop & INCB_EXTEND)) indic = 0;

        if (prop & EXTENDED_PICTOGRAPHIC) emoji = 1;
        else if (current == GCB_EXTEND && emoji == 1) { /* keep pictograph prefix */ }
        else if (current == GCB_ZWJ && emoji == 1) emoji = 2;
        else emoji = 0;

        if (current == GCB_REGIONAL_INDICATOR)
            ri_odd = previous == GCB_REGIONAL_INDICATOR ? !ri_odd : 1;
        else ri_odd = 0;
        previous = current;
        first = 0;
    }
    boundaries[length] = 1;
    return 0;
}
