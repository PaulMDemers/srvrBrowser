#include "srvrui/coretext.h"
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* A single shaped run and each raster tile are explicitly bounded. */
enum { MAX_RUN_BYTES = 65536, TILE = 256 };
typedef struct {
    CFStringRef string;
    CTFontRef font;
    CTLineRef line;
    sb_metrics metrics;
} shaped;

static void release_shape(shaped *s) {
    if (s->line)
        CFRelease(s->line);
    if (s->font)
        CFRelease(s->font);
    if (s->string)
        CFRelease(s->string);
    *s = (shaped){0};
}
static int shape(shaped *s, int size, const char *text) {
    *s = (shaped){0};
    if (!text || size < 4 || size > 288)
        return -1;
    size_t length = strlen(text);
    if (length > MAX_RUN_BYTES)
        return -1;
    s->string = CFStringCreateWithBytes(kCFAllocatorDefault, (const UInt8 *)text, (CFIndex)length,
                                        kCFStringEncodingUTF8, false);
    s->font = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, NULL);
    if (!s->string || !s->font)
        goto failure;
    const void *keys[] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName};
    const void *values[] = {s->font, kCFBooleanTrue};
    CFDictionaryRef attrs =
        CFDictionaryCreate(kCFAllocatorDefault, keys, values, 2, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    if (!attrs)
        goto failure;
    CFAttributedStringRef attributed =
        CFAttributedStringCreate(kCFAllocatorDefault, s->string, attrs);
    CFRelease(attrs);
    if (!attributed)
        goto failure;
    s->line = CTLineCreateWithAttributedString(attributed);
    CFRelease(attributed);
    if (!s->line)
        goto failure;
    CGFloat asc = 0, desc = 0, leading = 0;
    double width = CTLineGetTypographicBounds(s->line, &asc, &desc, &leading);
    if (asc < CTFontGetAscent(s->font))
        asc = CTFontGetAscent(s->font);
    if (desc < CTFontGetDescent(s->font))
        desc = CTFontGetDescent(s->font);
    if (!isfinite(width) || !isfinite(asc) || !isfinite(desc) || width < 0 || width > INT_MAX ||
        asc < 0 || desc < 0 || asc > INT_MAX || desc > INT_MAX)
        goto failure;
    s->metrics = (sb_metrics){(int)ceil(width), (int)ceil(asc), (int)ceil(desc)};
    return 0;
failure:
    release_shape(s);
    return -1;
}
sb_metrics sb_ct_measure(int size, const char *text) {
    shaped s;
    if (shape(&s, size, text))
        return (sb_metrics){-1, 0, 0};
    sb_metrics result = s.metrics;
    release_shape(&s);
    return result;
}
/* Convert between UTF-16 CoreText indices and UTF-8 byte offsets. */
static size_t byte_index(CFStringRef str, CFIndex index) {
    CFIndex bytes = 0;
    if (index < 0 || index > CFStringGetLength(str))
        return SIZE_MAX;
    if (CFStringGetBytes(str, CFRangeMake(0, index), kCFStringEncodingUTF8, 0, false, NULL, 0,
                         &bytes) != index)
        return SIZE_MAX;
    return (size_t)bytes;
}
static CFIndex composed_index(CFStringRef str, size_t wanted) {
    CFIndex end = CFStringGetLength(str), i = 0;
    size_t consumed = 0;
    while (i < end) {
        CFRange cluster = CFStringGetRangeOfComposedCharactersAtIndex(str, i);
        CFIndex next = cluster.location + cluster.length, bytes = 0;
        if (next <= i || CFStringGetBytes(str, CFRangeMake(i, next - i), kCFStringEncodingUTF8, 0,
                                          false, NULL, 0, &bytes) != next - i)
            return -1;
        consumed += (size_t)bytes;
        if (consumed > wanted)
            return i;
        i = next;
    }
    return wanted == consumed ? end : -1;
}
int sb_ct_advance(int size, const char *text, size_t byte_offset) {
    shaped s;
    if (shape(&s, size, text))
        return -1;
    CFIndex index = composed_index(s.string, byte_offset);
    int result = -1;
    if (index >= 0) {
        CGFloat offset = CTLineGetOffsetForStringIndex(s.line, index, NULL);
        if (isfinite(offset) && offset >= 0 && offset <= INT_MAX)
            result = (int)lround(offset);
    }
    release_shape(&s);
    return result;
}
size_t sb_ct_caret(int size, const char *text, int x) {
    shaped s;
    if (shape(&s, size, text))
        return SIZE_MAX;
    CFIndex count = CFStringGetLength(s.string);
    CFIndex index = CTLineGetStringIndexForPosition(s.line, CGPointMake(x, 0));
    size_t result = SIZE_MAX;
    if (index == kCFNotFound) {
        CGFloat first = CTLineGetOffsetForStringIndex(s.line, 0, NULL);
        CGFloat last = CTLineGetOffsetForStringIndex(s.line, count, NULL);
        index = fabs((double)x - first) <= fabs((double)x - last) ? 0 : count;
    }
    if (index >= 0 && index <= count) {
        CFIndex left, right;
        if (index == count)
            left = right = count;
        else {
            CFRange cluster = CFStringGetRangeOfComposedCharactersAtIndex(s.string, index);
            left = cluster.location;
            right = cluster.location + cluster.length;
        }
        CGFloat a = CTLineGetOffsetForStringIndex(s.line, left, NULL);
        CGFloat b = CTLineGetOffsetForStringIndex(s.line, right, NULL);
        CFIndex closest = fabs((double)x - a) <= fabs((double)x - b) ? left : right;
        result = byte_index(s.string, closest);
    }
    release_shape(&s);
    return result;
}
/* CoreGraphics supplies premultiplied RGBA. Preserve the source color so
 * native color glyphs composite correctly alongside ordinary text. */
static uint32_t blend(const unsigned char *src, uint32_t bg) {
    unsigned alpha = src[3];
    uint32_t result = 0;
    for (unsigned i = 0; i < 3; ++i) {
        unsigned shift = 16 - i * 8;
        unsigned component = src[i] + ((((bg >> shift) & 255) * (255 - alpha) + 127) / 255);
        if (component > 255)
            component = 255;
        result |= component << shift;
    }
    return result;
}
int sb_ct_draw(struct desk_canvas *canvas, int size, int x, int y, const char *text,
               uint32_t color) {
    if (!canvas || !canvas->pixels)
        return -1;
    shaped s;
    if (shape(&s, size, text))
        return -1;
    CGRect bounds = CTLineGetBoundsWithOptions(s.line, kCTLineBoundsUseGlyphPathBounds);
    if (CGRectIsNull(bounds) || CGRectIsEmpty(bounds)) {
        release_shape(&s);
        return 0;
    }
    int scale = (int)desk_canvas_scale(canvas);
    struct desk_rect clip = desk_canvas_physical_rect(canvas, canvas->clip);
    double l = ((double)x + CGRectGetMinX(bounds) - 2) * scale;
    double r = ((double)x + CGRectGetMaxX(bounds) + 2) * scale;
    double t = ((double)y + s.metrics.ascent - CGRectGetMaxY(bounds) - 2) * scale;
    double b = ((double)y + s.metrics.ascent - CGRectGetMinY(bounds) + 2) * scale;
    int x0 = clip.x, y0 = clip.y, x1 = clip.x + clip.w, y1 = clip.y + clip.h;
    if (l > x0)
        x0 = l >= x1 ? x1 : (int)floor(l);
    if (t > y0)
        y0 = t >= y1 ? y1 : (int)floor(t);
    if (r < x1)
        x1 = r <= x0 ? x0 : (int)ceil(r);
    if (b < y1)
        y1 = b <= y0 ? y0 : (int)ceil(b);
    if (x0 >= x1 || y0 >= y1) {
        release_shape(&s);
        return 0;
    }
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    unsigned char *buffer = malloc(TILE * TILE * 4);
    if (!space || !buffer) {
        if (space)
            CGColorSpaceRelease(space);
        free(buffer);
        release_shape(&s);
        return -1;
    }
    int result = 0;
    for (int ty = y0; ty < y1 && !result; ty += TILE)
        for (int tx = x0; tx < x1; tx += TILE) {
            int w = x1 - tx < TILE ? x1 - tx : TILE, h = y1 - ty < TILE ? y1 - ty : TILE;
            size_t stride = (size_t)w * 4;
            memset(buffer, 0, stride * (size_t)h);
            CGContextRef ctx =
                CGBitmapContextCreate(buffer, w, h, 8, stride, space,
                                      kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast);
            if (!ctx) {
                result = -1;
                break;
            }
            CGContextSetShouldAntialias(ctx, true);
            CGContextSetShouldSmoothFonts(ctx, false);
            CGContextSetRGBFillColor(ctx, ((color >> 16) & 255) / 255.0,
                                     ((color >> 8) & 255) / 255.0, (color & 255) / 255.0, 1);
            CGContextTranslateCTM(ctx, -tx, h + ty);
            CGContextScaleCTM(ctx, scale, -scale);
            CGContextSetTextMatrix(ctx, CGAffineTransformMakeScale(1, -1));
            CGContextSetTextPosition(ctx, x, y + s.metrics.ascent);
            CTLineDraw(s.line, ctx);
            CGContextRelease(ctx);
            for (int py = 0; py < h; ++py)
                for (int px = 0; px < w; ++px) {
                    const unsigned char *src = buffer + (size_t)py * stride + (size_t)px * 4;
                    if (src[3]) {
                        uint32_t *pixel =
                            canvas->pixels + (size_t)(ty + py) * canvas->stride + tx + px;
                        *pixel = blend(src, *pixel);
                        ++canvas->pixel_writes;
                    }
                }
        }
    free(buffer);
    CGColorSpaceRelease(space);
    release_shape(&s);
    return result;
}
