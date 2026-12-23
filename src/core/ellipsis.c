#include "core/internal.h"

/* Limit measurement and shaping independently of the document input limit.
 * Every probe shapes a whole prefix plus marker, preserving pair adjustments. */
int sb_ellipsize(const char *text, char *out, size_t capacity, int size, int width,
                 sb_measure_fn measure, void *context,
                 int (*boundaries)(const char *, size_t, unsigned char *)) {
    static const char marker[] = "\xe2\x80\xa6";
    char source[1025], trial[1025];
    unsigned char map[1025] = {0};
    uint16_t positions[1025];
    size_t length = 0, count = 0, low, high;
    bool truncated;
    sb_metrics m;
    if (!text || !out || !measure || !capacity || capacity > sizeof source || width < 0)
        return -1;
    while (length + 1 < capacity && text[length]) ++length;
    truncated = text[length] != 0;
    if (truncated)
        while (length && ((unsigned char)text[length] & 0xc0) == 0x80) --length;
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)text[i];
        source[i] = c < 32 || c == 127 ? ' ' : (char)c;
    }
    source[length] = 0;
    if (!truncated) {
        m = measure(context, size, source);
        if (m.width < 0) return -1;
        if (m.width <= width) { memcpy(out, source, length + 1); return 0; }
    }
    if (capacity < sizeof marker) { out[0] = 0; return 0; }
    m = measure(context, size, marker);
    if (m.width < 0) return -1;
    if (m.width > width) { out[0] = 0; return 0; }
    if (boundaries) {
        if (boundaries(source, length, map) || !map[0]) return -1;
    } else {
        for (size_t i = 0; i <= length; ++i)
            map[i] = i == length || ((unsigned char)source[i] & 0xc0) != 0x80;
    }
    for (size_t i = 0; i <= length; ++i)
        if (map[i] && (i == length || ((unsigned char)source[i] & 0xc0) != 0x80) &&
            i + sizeof marker <= capacity && !(truncated && i == length))
            positions[count++] = (uint16_t)i;
    if (!count) { memcpy(out, marker, sizeof marker); return 0; }
    low = 0; high = count;
    while (low + 1 < high) {
        size_t mid = low + (high - low) / 2, n = positions[mid];
        memcpy(trial, source, n); memcpy(trial + n, marker, sizeof marker);
        m = measure(context, size, trial);
        if (m.width < 0) return -1;
        if (m.width <= width) low = mid; else high = mid;
    }
    memcpy(out, source, positions[low]);
    memcpy(out + positions[low], marker, sizeof marker);
    return 0;
}
