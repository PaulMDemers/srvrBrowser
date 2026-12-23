#include "srvrui/coretext.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void raster(const char *text, unsigned scale) {
    enum { WIDTH = 220, HEIGHT = 110, PITCH = 227 };
    int stride = PITCH * (int)scale, rows = HEIGHT * (int)scale;
    size_t count = (size_t)stride * rows, bytes = count * sizeof(uint32_t);
    uint32_t *full = malloc(bytes), *tiles = malloc(bytes), *replacement = malloc(bytes);
    assert(full && tiles && replacement);
    for (size_t i = 0; i < count; ++i)
        full[i] = tiles[i] = replacement[i] = 0xc2d7eb;
    struct desk_canvas a, b, c;
    assert(!desk_canvas_init_scaled(&a, full, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&b, tiles, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&c, replacement, WIDTH, HEIGHT, stride, scale));
    assert(!sb_ct_draw(&a, 28, 17, 19, text, 0x5b174b));
    assert(!sb_ct_draw(&c, 28, 17, 19, "\xef\xbf\xbd", 0x5b174b));
    for (int y = 0; y < HEIGHT; y += 13)
        for (int x = 0; x < WIDTH; x += 23) {
            desk_clip(&b, (struct desk_rect){x, y, 23, 13});
            struct desk_rect previous = b.clip;
            assert(!sb_ct_draw(&b, 28, 17, 19, text, 0x5b174b));
            assert(!memcmp(&previous, &b.clip, sizeof(previous)));
        }
    assert(!memcmp(full, tiles, bytes));
    assert(memcmp(full, replacement, bytes));
    int ink = 0, partial = 0;
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < stride; ++x) {
            uint32_t pixel = full[(size_t)y * stride + x];
            if (x >= WIDTH * (int)scale)
                assert(pixel == 0xc2d7eb);
            else if (pixel != 0xc2d7eb) {
                ++ink;
                if (pixel != 0x5b174b)
                    ++partial;
            }
        }
    assert(ink > 0 && partial > 0);
    free(full);
    free(tiles);
    free(replacement);
}
static void emoji(unsigned scale) {
    enum { WIDTH = 100, HEIGHT = 80 };
    uint32_t pixels[WIDTH * HEIGHT * 4];
    int stride = WIDTH * (int)scale, rows = HEIGHT * (int)scale;
    for (int i = 0; i < stride * rows; ++i)
        pixels[i] = 0xffffff;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH, HEIGHT, stride, scale));
    assert(!sb_ct_draw(&canvas, 36, 8, 8, "\xf0\x9f\x99\x82", 0x102030));
    int colored = 0;
    for (int i = 0; i < stride * rows; ++i) {
        unsigned r = (pixels[i] >> 16) & 255, g = (pixels[i] >> 8) & 255;
        if (r > g + 20)
            ++colored;
    }
    assert(colored > 0);
}
int main(void) {
    const char *cjk = "\xe6\xbc\xa2\xe5\xad\x97";
    const char *arabic = "\xd9\x85\xd8\xb1\xd8\xad\xd8\xa8\xd8\xa7";
    const char *combined = "e\xcc\x81x";
    for (int size = 8; size <= 48; size += 20) {
        sb_metrics c = sb_ct_measure(size, cjk), a = sb_ct_measure(size, arabic);
        assert(c.width > 0 && c.ascent > 0 && c.descent > 0);
        assert(a.width > 0 && a.ascent > 0 && a.descent > 0);
        assert(sb_ct_advance(size, combined, 0) == sb_ct_advance(size, combined, 1));
        int after = sb_ct_advance(size, combined, 3);
        assert(after > 0 && sb_ct_caret(size, combined, after) == 3);
        int start = sb_ct_advance(size, arabic, 0),
            end = sb_ct_advance(size, arabic, strlen(arabic));
        assert(start > end && end >= 0);
        assert(sb_ct_caret(size, arabic, start) == 0);
        assert(sb_ct_caret(size, arabic, end) == strlen(arabic));
        assert(sb_ct_caret(size, arabic, -20) == strlen(arabic));
        assert(sb_ct_caret(size, arabic, start + 20) == 0);
    }
    assert(sb_ct_measure(3, cjk).width == -1 && sb_ct_caret(3, cjk, 0) == SIZE_MAX);
    assert(sb_ct_measure(16, "").width == 0 && sb_ct_caret(16, "", 0) == 0);
    assert(sb_ct_measure(16, "\xff").width == -1);
    char *oversized = malloc(65538);
    assert(oversized);
    memset(oversized, 'a', 65537);
    oversized[65537] = 0;
    assert(sb_ct_measure(16, oversized).width == -1 && sb_ct_advance(16, oversized, 0) == -1);
    free(oversized);
    for (unsigned scale = 1; scale <= 2; ++scale) {
        raster(cjk, scale);
        raster(arabic, scale);
        raster(combined, scale);
        raster("\xf0\x9f\x99\x82", scale);
        emoji(scale);
    }
    puts("CoreText tests passed");
    return 0;
}
