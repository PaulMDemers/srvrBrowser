#include "coretext.h"
#include <CoreFoundation/CoreFoundation.h>
#include <limits.h>
#include <string.h>

/* CF ranges use UTF-16 indices; walk the validated UTF-8 bytes once while
 * advancing over composed ranges, without building an index map. */
int sb_ct_boundaries(const char *text, size_t length, unsigned char *boundaries) {
    CFStringRef string;
    CFIndex units, unit = 0;
    size_t byte = 0;
    if ((!text && length) || !boundaries || length > (size_t)LONG_MAX)
        return -1;
    string = CFStringCreateWithBytes(kCFAllocatorDefault, (const UInt8 *)(text ? text : ""),
                                     (CFIndex)length, kCFStringEncodingUTF8, false);
    if (!string)
        return -1;
    units = CFStringGetLength(string);
    memset(boundaries, 0, length + 1);
    boundaries[0] = 1;
    while (unit < units) {
        CFRange range = CFStringGetRangeOfComposedCharactersAtIndex(string, unit);
        CFIndex end;
        if (range.location != unit || range.length <= 0 || range.length > units - unit) {
            CFRelease(string);
            return -1;
        }
        end = unit + range.length;
        while (unit < end) {
            unsigned char c;
            size_t step;
            if (byte >= length) {
                CFRelease(string);
                return -1;
            }
            c = (unsigned char)text[byte];
            step = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
            if (step > length - byte || (step == 4 && end - unit < 2)) {
                CFRelease(string);
                return -1;
            }
            byte += step;
            unit += step == 4 ? 2 : 1;
        }
        boundaries[byte] = 1;
    }
    CFRelease(string);
    return byte == length ? 0 : -1;
}
