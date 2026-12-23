#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Independent box oracle: min 40 wins over max 20. Content-box adds
 * 3px padding and 2px border per side; border-box includes them. */
static void check(int border_box, int zoom, int scale) {
    char html[512];
    int n = snprintf(html, sizeof html, "<style>body{margin:0;background:#204060}"
        "a{display:block;box-sizing:%s;margin:5px;width:10px;height:10px;"
        "min-width:40px;max-width:20px;min-height:40px;max-height:20px;"
        "padding:3px;border:2px solid #0000aa;background:#aa0000}</style><a href='#x'></a>",
        border_box ? "border-box" : "content-box");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    int width = 80 * zoom, height = 80 * zoom, scroll = 3 * zoom;
    assert(v && !sb_view_load_html(v, html, (size_t)n) && !sb_view_layout(v, width) &&
           !sb_view_set_zoom(v, 100 * zoom));
    int stride = width * scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    struct desk_rect clip = {2 * zoom, 2 * zoom, 70 * zoom, 70 * zoom};
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    desk_clip(&canvas, clip);
    struct desk_rect saved = canvas.clip;
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,width,height}, scroll));
    assert(!memcmp(&saved, &canvas.clip, sizeof saved));
    int side = border_box ? 40 : 50;
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int lx = x / scale, ly = y / scale, dx = lx / zoom, dy = (ly + scroll) / zoom;
        int inside = x < width * scale && lx >= clip.x && lx < clip.x + clip.w &&
                     ly >= clip.y && ly < clip.y + clip.h;
        uint32_t expected = 0xaaaaaaaa; int linked = 0;
        if (inside) {
            expected = 0x204060;
            if (dx >= 5 && dx < 5 + side && dy >= 5 && dy < 5 + side) {
                linked = 1;
                expected = dx < 7 || dx >= 3 + side || dy < 7 || dy >= 3 + side ? 0x0000aa : 0xaa0000;
            }
        }
        assert(pixels[(size_t)y * stride + x] == expected);
        if (inside && x % scale == 0 && y % scale == 0) {
            size_t hit = sb_view_link_at(v, lx, ly + scroll);
            if (linked) assert(hit && !strcmp(sb_view_link_href(v, hit), "#x"));
            else assert(!hit);
        }
    }
    free(pixels); sb_view_destroy(v);
}
int main(void) {
    for (int box = 0; box < 2; ++box) for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(box, zoom, scale);
    puts("minimum size paint passed");
    return 0;
}
