#include "srvrui/atlas.h"
#include <limits.h>

static const struct desk_font *base_font(int size) {
    return size < 18 ? &desk_font_16 : &desk_font_20;
}
static int base_size(int size) { return size < 18 ? 16 : 20; }
static int scaled(int n, int size, int base) { return (n * size + base / 2) / base; }
static const struct desk_glyph *lookup(const struct desk_font *font, uint32_t cp) {
    unsigned lo = 0, hi = font->count;
    while (lo < hi) {
        unsigned mid = lo + (hi - lo) / 2;
        if (font->glyphs[mid].codepoint < cp)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo < font->count && font->glyphs[lo].codepoint == cp ? &font->glyphs[lo]
                                                                : &font->glyphs[font->count - 1];
}
int sb_atlas_x_height(int size) {
    const struct desk_glyph *glyph = lookup(base_font(size), 'x');
    return scaled(-glyph->top, size, base_size(size));
}
int sb_atlas_covers(int size, const char *text) {
    const struct desk_font *font = base_font(size);
    while (*text) {
        if ((unsigned char)*text < 128) {
            ++text;
            continue;
        }
        uint32_t cp = desk_utf8_next(&text);
        if (lookup(font, cp)->codepoint != cp) return 0;
    }
    return 1;
}
sb_metrics sb_atlas_measure(int size, const char *text) {
    const struct desk_font *font = base_font(size);
    int base = base_size(size);
    int ascent = scaled(font->ascent, size, base), height = scaled(font->line_height, size, base);
    if (size == 16 || size == 20)
        return (sb_metrics){desk_text_width(font, text), font->ascent,
                            font->line_height - font->ascent};
    int64_t line = 0, max = 0;
    uint32_t cp;
    while ((cp = desk_utf8_next(&text))) {
        if (cp == '\n') {
            if (line > max)
                max = line;
            line = 0;
        } else {
            line += scaled(lookup(font, cp)->advance, size, base);
            if (line > INT_MAX)
                line = INT_MAX;
        }
    }
    if (line > max)
        max = line;
    return (sb_metrics){(int)max, ascent, height - ascent};
}
static uint32_t blend(uint32_t fg, uint32_t bg, unsigned alpha) {
    uint32_t result = 0;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        unsigned a = (fg >> shift) & 255, b = (bg >> shift) & 255;
        result |= ((a * alpha + b * (255 - alpha) + 127) / 255) << shift;
    }
    return result;
}
static int floor_int(double x) {
    int n = (int)x;
    return n > x ? n - 1 : n;
}
/* Bilinear alpha with transparent samples just outside the glyph. */
static double alpha_at(const struct desk_font_raster *raster, const struct desk_glyph *g, double x,
                       double y) {
    x -= 0.5;
    y -= 0.5;
    int ix = floor_int(x), iy = floor_int(y);
    double fx = x - ix, fy = y - iy, result = 0;
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            int sx = ix + i, sy = iy + j;
            if (sx >= 0 && sy >= 0 && sx < g->width && sy < g->height) {
                double weight = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
                result += raster->alpha[g->offset + (size_t)sy * g->width + (size_t)sx] * weight;
            }
        }
    return result;
}
void sb_atlas_draw(struct desk_canvas *c, int size, int x, int y, const char *text,
                   uint32_t color) {
    const struct desk_font *font = base_font(size);
    if (size == 16 || size == 20) {
        desk_text(c, font, x, y, text, color);
        return;
    }
    struct desk_font_raster primary = {font->glyphs, font->alpha};
    const struct desk_font_raster *raster = font->density2 ? font->density2 : &primary;
    int source_scale = font->density2 ? 2 : 1;
    int base = base_size(size), scale = (int)desk_canvas_scale(c);
    int ascent = scaled(font->ascent, size, base),
        line_height = scaled(font->line_height, size, base);
    int64_t pen = x, baseline = (int64_t)y + ascent;
    struct desk_rect clip = desk_canvas_physical_rect(c, c->clip);
    uint32_t cp;
    while ((cp = desk_utf8_next(&text))) {
        if (cp == '\n') {
            pen = x;
            baseline += line_height;
            continue;
        }
        const struct desk_glyph *g = lookup(font, cp);
        const struct desk_glyph *r = &raster->glyphs[g - font->glyphs];
        double factor = (double)size * scale / (base * source_scale);
        double left = (double)pen * scale + r->left * factor;
        double top = (double)baseline * scale + r->top * factor;
        double right = left + r->width * factor, bottom = top + r->height * factor;
        /* Restrict before integer conversion; coordinates may originate far off-canvas. */
        int x0 = clip.x, y0 = clip.y, x1 = clip.x + clip.w, y1 = clip.y + clip.h;
        if (left > x0)
            x0 = left >= x1 ? x1 : (int)left;
        if (top > y0)
            y0 = top >= y1 ? y1 : (int)top;
        if (right < x1)
            x1 = right <= x0 ? x0 : (int)right + 1;
        if (bottom < y1)
            y1 = bottom <= y0 ? y0 : (int)bottom + 1;
        for (int py = y0; py < y1; ++py)
            for (int px = x0; px < x1; ++px) {
                double sum = 0;
                /* Upscaling needs only bilinear filtering. Use a bounded area
                 * sample for downscaling to retain narrow strokes. */
                int samples = factor >= 1 ? 1 : factor >= 0.5 ? 2 : 4;
                for (int sy = 0; sy < samples; ++sy)
                    for (int sx = 0; sx < samples; ++sx) {
                        double ax = ((px + (sx + 0.5) / samples) - left) / factor;
                        double ay = ((py + (sy + 0.5) / samples) - top) / factor;
                        sum += alpha_at(raster, r, ax, ay);
                    }
                unsigned alpha = (unsigned)(sum / (samples * samples) + 0.5);
                if (alpha) {
                    uint32_t *pixel = c->pixels + (size_t)py * c->stride + px;
                    *pixel = blend(color, *pixel, alpha);
                    ++c->pixel_writes;
                }
            }
        pen += scaled(g->advance, size, base);
        if (pen > INT32_MAX || baseline > INT32_MAX)
            return;
    }
}
