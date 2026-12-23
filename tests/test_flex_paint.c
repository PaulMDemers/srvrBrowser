#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* A 145px content box loses 9px to the gap and 4px to the right border.
 * The remaining 132px splits into 88px and 44px. The first column holds
 * a shorter row with two 42px links and a 4px gap of its own. */
static const char page[] =
    "<style>body{padding:3px;background-color:#f0ead6}"
    "main{display:flex;gap:9px;padding:2px;border:1px solid #122145;"
    "height:90px;max-height:72px;box-sizing:border-box;background-color:#ddddee}"
    "section{flex:2;background-color:#dafaed} nav{display:flex;column-gap:4px}"
    "a{flex:1} #first{height:30px;background-color:#eb7128}"
    "#second{background-color:#278066}"
    "#third{border:2px solid #921054;background-color:#ffdd88}</style>"
    "<main><section><nav><a href='one' id=first></a><a href='two' id=second></a></nav>"
    "</section><a href='three' id=third></a></main>";

static uint32_t expected(int x, int y, const char **href) {
    *href = NULL;
    if (x < 3 || x >= 154 || y < 3 || y >= 75) return 0xf0ead6;
    if (x == 3 || x == 153 || y == 3 || y == 74) return 0x122145;
    if (x < 6 || x >= 151 || y < 6 || y >= 72 || (x >= 94 && x < 103)) return 0xddddee;
    if (x >= 103) {
        *href = "three";
        return x < 105 || x >= 149 || y < 8 || y >= 70 ? 0x921054 : 0xffdd88;
    }
    if (y >= 36 || (x >= 48 && x < 52)) return 0xdafaed;
    *href = x < 48 ? "one" : "two";
    return x < 48 ? 0xeb7128 : 0x278066;
}

static void check(sb_view *view, int zoom, int scale) {
    const int width = 157 * zoom, height = 86 * zoom, scroll = 5 * zoom;
    const int stride = width * scale, rows = height * scale;
    struct desk_canvas canvas;
    struct desk_rect frame = {0, 0, width, height};
    uint32_t *pixels = calloc((size_t)stride * rows, sizeof(*pixels));
    assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    assert(sb_view_height(view) == 78 * zoom);
    for (int y = 0; y < height; y += 17) {
        desk_clip(&canvas, (struct desk_rect){0, y, width, 17});
        assert(!sb_srvrui_paint(view, &canvas, frame, scroll));
    }
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < stride; ++x) {
            const char *href;
            uint32_t color = expected(x / scale / zoom, (y / scale + scroll) / zoom, &href);
            assert(pixels[y * stride + x] == color);
            if (x % scale || y % scale) continue;
            size_t hit = sb_srvrui_link_at(view, frame, scroll, x / scale, y / scale);
            if (href) assert(hit && !strcmp(sb_view_link_href(view, hit), href));
            else assert(!hit);
        }
    }
    free(pixels);
}

int main(void) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, sizeof(page) - 1));
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, zoom, scale);
    sb_view_destroy(view);
    return 0;
}
