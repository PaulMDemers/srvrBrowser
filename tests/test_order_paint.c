#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void pixels_case(const char *container, const int xs[4], const int ys[4]) {
    char html[1024];
    int n = snprintf(html, sizeof html, "<style>body{background:white}.box{%s;width:40px;height:40px;"
        "background:#eeeeee}a{display:block;width:20px;height:20px}#a{order:2;background:#aa0000}"
        "#b{order:-1;background:#00aa00}#c{order:-1;background:#0000aa}#d{background:#aaaa00}</style>"
        "<div class=box><a id=a href=one></a><a id=b href=two></a>"
        "<a id=c href=three></a><a id=d href=four></a></div>", container);
    assert(n > 0 && (size_t)n < sizeof html);
    const uint32_t colors[] = {0xaa0000,0x00aa00,0x0000aa,0xaaaa00};
    const char *href[] = {"one","two","three","four"};
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    for (int zoom = 1; zoom <= 2; ++zoom) {
        int width = 50 * zoom, height = 50 * zoom;
        assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, width));
        for (int scale = 1; scale <= 2; ++scale) {
            int stride = width * scale;
            uint32_t *pixels = calloc((size_t)stride * height * scale, sizeof(*pixels));
            struct desk_canvas canvas;
            assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
            assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
            for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
                int dx = x / zoom, dy = y / zoom, item = -1;
                uint32_t expected = dx < 40 && dy < 40 ? 0xeeeeee : 0xffffff;
                for (int i = 0; i < 4; ++i)
                    if (dx >= xs[i] && dx < xs[i] + 20 && dy >= ys[i] && dy < ys[i] + 20) {
                        expected = colors[i]; item = i;
                    }
                for (int yy = 0; yy < scale; ++yy) for (int xx = 0; xx < scale; ++xx)
                    assert(pixels[(y * scale + yy) * stride + x * scale + xx] == expected);
                size_t hit = sb_view_link_at(v, x, y);
                if (item >= 0) assert(hit && !strcmp(sb_view_link_href(v, hit), href[item]));
                else assert(!hit);
            }
            free(pixels);
        }
    }
    sb_view_destroy(v);
}
static void overlap_case(const char *container, int column, int stacking) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{background:white}.box{%s;width:40px;height:40px;background:#eeeeee}"
        "a{display:block;width:20px;height:20px}"
        "#a{order:1;position:relative;%s;background:#aa0000;%s}"
        "#b{order:-1;background:#0000aa;%s}</style>"
        "<div class=box><a id=a href=one></a><a id=b href=two></a></div>",
        container, column ? "top:-20px" : "left:-20px",
        stacking == 2 ? "z-index:2" : "", stacking ? "z-index:2" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n) && !sb_view_layout(v, 60));
    uint32_t top = stacking == 1 ? 0x0000aa : 0xaa0000;
    const char *href = stacking == 1 ? "two" : "one";
    for (int scale = 1; scale <= 2; ++scale) {
        enum { WIDTH = 60, HEIGHT = 60 };
        int stride = WIDTH * scale;
        uint32_t *pixels = calloc((size_t)stride * HEIGHT * scale, sizeof(*pixels));
        struct desk_canvas canvas;
        assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, WIDTH, HEIGHT, stride, scale));
        assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
        for (int y = 0; y < HEIGHT; ++y) for (int x = 0; x < WIDTH; ++x) {
            int overlap = x < 20 && y < 20;
            uint32_t expected = overlap ? top : (x < 40 && y < 40 ? 0xeeeeee : 0xffffff);
            for (int dy = 0; dy < scale; ++dy) for (int dx = 0; dx < scale; ++dx)
                assert(pixels[(y * scale + dy) * stride + x * scale + dx] == expected);
            size_t hit = sb_view_link_at(v, x, y);
            if (overlap) assert(hit && !strcmp(sb_view_link_href(v, hit), href));
            else assert(!hit);
        }
        free(pixels);
    }
    sb_view_destroy(v);
}
int main(void) {
    const int rx[] = {20,0,20,0}, ry[] = {20,0,0,20};
    const int rr[] = {0,20,0,20};
    const int cx[] = {20,0,0,20}, cy[] = {20,0,20,0}, cr[] = {0,20,0,20};
    pixels_case("display:flex;flex-wrap:wrap", rx, ry);
    pixels_case("display:flex;flex-wrap:wrap;flex-direction:row-reverse", rr, ry);
    pixels_case("display:flex;flex-wrap:wrap;flex-direction:column", cx, cy);
    pixels_case("display:flex;flex-wrap:wrap;flex-direction:column-reverse", cx, cr);
    pixels_case("display:grid;grid-template-columns:20px 20px;grid-template-rows:20px 20px", rx, ry);
    for (int stacking = 0; stacking < 3; ++stacking) {
        overlap_case("display:flex", 0, stacking);
        overlap_case("display:flex;flex-direction:column", 1, stacking);
        overlap_case("display:grid;grid-template-columns:20px 20px", 0, stacking);
    }
    puts("order pixel and hit checks passed");
    return 0;
}
