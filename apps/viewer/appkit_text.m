#include "appkit.h"
#include <math.h>

static BOOL visible_rect(NSRect rect) {
    return isfinite(rect.origin.x) && isfinite(rect.origin.y) &&
           isfinite(rect.size.width) && isfinite(rect.size.height) &&
           rect.size.width > 0 && rect.size.height > 0;
}

/* Binary searches split at whole composed-character boundaries. Prefix and
 * suffix visibility is monotonic for the current single-line LTR layout. */
NSRange viewer_mac_visible_range(SBPageElement *element) {
    NSString *text = element.accessibilityValue;
    if (![text isKindOfClass:[NSString class]] || text.length > 1024)
        return NSMakeRange(NSNotFound, 0);
    NSUInteger length = text.length;
    if (!length) {
        return visible_rect([element accessibilityFrameForRange:NSMakeRange(0, 0)]) ?
            NSMakeRange(0, 0) : NSMakeRange(NSNotFound, 0);
    }
    if (!visible_rect([element accessibilityFrameForRange:NSMakeRange(0, length)]))
        return NSMakeRange(NSNotFound, 0);
    NSUInteger lo = 0, hi = length;
    while (lo < hi) {
        NSRange cluster = [text rangeOfComposedCharacterSequenceAtIndex:lo + (hi - lo) / 2];
        NSUInteger end = NSMaxRange(cluster);
        if (visible_rect([element accessibilityFrameForRange:NSMakeRange(0, end)]))
            hi = cluster.location;
        else
            lo = end;
    }
    NSUInteger first = lo;
    lo = first;
    hi = length;
    while (lo < hi) {
        NSRange cluster = [text rangeOfComposedCharacterSequenceAtIndex:lo + (hi - lo) / 2];
        if (visible_rect([element accessibilityFrameForRange:NSMakeRange(cluster.location, length - cluster.location)]))
            lo = NSMaxRange(cluster);
        else
            hi = cluster.location;
    }
    return lo > first ? NSMakeRange(first, lo - first) : NSMakeRange(NSNotFound, 0);
}

NSRange viewer_mac_range_at_point(SBPageElement *element, NSPoint point) {
    if (!isfinite(point.x) || !isfinite(point.y)) return NSMakeRange(NSNotFound, 0);
    NSString *text = element.accessibilityValue;
    if (![text isKindOfClass:[NSString class]] || text.length == 0 || text.length > 1024)
        return NSMakeRange(NSNotFound, 0);
    NSUInteger lo = 0, hi = text.length;
    while (lo < hi) {
        NSRange cluster = [text rangeOfComposedCharacterSequenceAtIndex:lo + (hi - lo) / 2];
        NSRect prefix = [element accessibilityFrameForRange:NSMakeRange(0, NSMaxRange(cluster))];
        if (visible_rect(prefix) && point.x < NSMaxX(prefix))
            hi = cluster.location;
        else
            lo = NSMaxRange(cluster);
    }
    if (lo == text.length) return NSMakeRange(NSNotFound, 0);
    NSRange cluster = [text rangeOfComposedCharacterSequenceAtIndex:lo];
    NSRect rect = [element accessibilityFrameForRange:cluster];
    return visible_rect(rect) && NSPointInRect(point, rect) ? cluster : NSMakeRange(NSNotFound, 0);
}
