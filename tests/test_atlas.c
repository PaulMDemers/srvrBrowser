#include "core/internal.h"
#include "srvrui/atlas.h"
#include <assert.h>
#include <srvr_browser/srvrui.h>
#include <stdio.h>
#include <stdlib.h>

static void raster(int size, unsigned scale) {
    enum { WIDTH = 240, HEIGHT = 120, PITCH = 247 };
    int stride = PITCH * (int)scale, rows = HEIGHT * (int)scale;
    size_t bytes = (size_t)stride * (size_t)rows * sizeof(uint32_t);
    uint32_t *full = malloc(bytes), *tiles = malloc(bytes), *fallback = malloc(bytes);
    assert(full && tiles && fallback);
    for (size_t i = 0; i < bytes / sizeof(uint32_t); ++i)
        full[i] = tiles[i] = fallback[i] = 0xf4e8dc;
    struct desk_canvas a, b, c;
    assert(!desk_canvas_init_scaled(&a, full, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&b, tiles, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&c, fallback, WIDTH, HEIGHT, stride, scale));
    sb_atlas_draw(&a, size, 10, 8, "Alpha \xf0\x9f\x98\x80 Beta", 0x17324d);
    sb_atlas_draw(&c, size, 10, 8, "Alpha \xef\xbf\xbd Beta", 0x17324d);
    assert(!memcmp(full, fallback, bytes));
    for (int y = 0; y < HEIGHT; y += 19)
        for (int x = 0; x < WIDTH; x += 27) {
            desk_clip(&b, (struct desk_rect){x, y, 27, 19});
            sb_atlas_draw(&b, size, 10, 8, "Alpha \xf0\x9f\x98\x80 Beta", 0x17324d);
        }
    assert(!memcmp(full, tiles, bytes));
    int changed = 0, partial = 0;
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < stride; ++x) {
            uint32_t pixel = full[(size_t)y * stride + x];
            if (x >= WIDTH * (int)scale)
                assert(pixel == 0xf4e8dc);
            else if (pixel != 0xf4e8dc) {
                ++changed;
                if (pixel != 0x17324d)
                    ++partial;
            }
        }
    assert(changed && partial);
    free(full);
    free(tiles);
    free(fallback);
}
static void original(int size, unsigned scale) {
    enum { WIDTH = 240, HEIGHT = 50 };
    uint32_t a[WIDTH * HEIGHT * 4], b[WIDTH * HEIGHT * 4];
    size_t count = WIDTH * HEIGHT * scale * scale;
    for (size_t i = 0; i < count; ++i)
        a[i] = b[i] = 0xffffff;
    struct desk_canvas x, y;
    assert(!desk_canvas_init_scaled(&x, a, WIDTH, HEIGHT, WIDTH * (int)scale, scale));
    assert(!desk_canvas_init_scaled(&y, b, WIDTH, HEIGHT, WIDTH * (int)scale, scale));
    const struct desk_font *f = size == 16 ? &desk_font_16 : &desk_font_20;
    desk_text(&x, f, 3, 2, "Exact original", 0x102030);
    sb_atlas_draw(&y, size, 3, 2, "Exact original", 0x102030);
    assert(!memcmp(a, b, count * sizeof(*a)));
    sb_metrics m = sb_atlas_measure(size, "Exact original");
    assert(m.width == desk_text_width(f, "Exact original") && m.ascent == f->ascent &&
           m.ascent + m.descent == f->line_height);
}
static void scaled_image(void) {
    sb_view v = {0};
    sb_node node = {0};
    sb_command cmd = {0};
    uint32_t source[] = {0xff0000, 0x00ff00, 0x0000ff, 0xffff00};
    node.pixels = source;
    node.image_width = 2;
    node.image_height = 2;
    v.doc.nodes = &node;
    v.doc.count = 1;
    cmd.op = SB_IMAGE;
    cmd.w = 6;
    cmd.h = 4;
    cmd.x = 2;
    cmd.y = 3;
    v.layout.width = 20;
    v.layout.commands = &cmd;
    v.layout.count = 1;
    for (unsigned scale = 1; scale <= 2; ++scale) {
        uint32_t pixels[30 * 20 * 4];
        struct desk_canvas canvas;
        int stride = 30 * (int)scale;
        assert(!desk_canvas_init_scaled(&canvas, pixels, 30, 20, stride, scale));
        assert(!sb_srvrui_paint(&v, &canvas, (struct desk_rect){5, 4, 20, 12}, 0));
        assert(pixels[7 * scale * stride + 7 * scale] == 0xff0000);
        assert(pixels[7 * scale * stride + 12 * scale] == 0x00ff00);
        assert(pixels[10 * scale * stride + 7 * scale] == 0x0000ff);
        assert(pixels[10 * scale * stride + 12 * scale] == 0xffff00);
    }
}
static void zoom_selection(void) {
    const char html[] = "<p><a href='#x'>alphabetical</a></p><p id=x>end</p>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v);
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 240));
    assert(!sb_view_set_zoom(v, 175));
    const sb_command *word = NULL;
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_TEXT &&
            !strcmp(v->layout.commands[i].text, "alphabetical"))
            word = &v->layout.commands[i];
    assert(word && word->font_size == 28 && word->w == sb_atlas_measure(28, word->text).width);
    int x = sb_text_advance(v, word, 3);
    assert(x == sb_atlas_measure(28, "alp").width && x > 0 && x < word->w);
    assert(sb_view_link_at(v, word->x + x, word->y + 1) == word->link);
    assert(!sb_view_select(v, word->text_offset + 3, word->text_offset + 7));
    uint32_t pixels[240 * 100];
    struct desk_canvas canvas;
    assert(!desk_canvas_init(&canvas, pixels, 240, 100, 240));
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, 240, 100}, 0));
    assert(pixels[(size_t)word->y * 240 + word->x + x] == 0x205ca8);
    sb_view_destroy(v);
}
int main(void) {
    for (int size = 4; size <= 288; ++size) {
        sb_metrics all = sb_atlas_measure(size, "ABC"), a = sb_atlas_measure(size, "A"),
                   bc = sb_atlas_measure(size, "BC");
        assert(all.width == a.width + bc.width && all.ascent > 0 && all.descent >= 0);
        assert(sb_atlas_measure(size, "\xf0\x9f\x98\x80").width ==
               sb_atlas_measure(size, "\xef\xbf\xbd").width);
    }
    for (unsigned scale = 1; scale <= 2; ++scale) {
        original(16, scale);
        original(20, scale);
        raster(8, scale);
        raster(13, scale);
        raster(31, scale);
        raster(48, scale);
        raster(288, scale);
    }
    scaled_image();
    zoom_selection();
    puts("Scaled atlas tests passed");
    return 0;
}
