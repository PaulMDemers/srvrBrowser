#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Most absolute CSS lengths round before zoom. The flex gap retains its
 * 2.5px value: it paints as 3px at 100% and 5px at 200%. The box has
 * 96x16 content, 1px padding and border. Its red and blue items have 38x11
 * and 16x12 content; the green absolute link is 24x8. */
static const char geometry[] =
    "<style>body{margin:0;background:white}"
    ".outer{position:relative;width:100px}.box{display:flex;width:1in;height:1pc;padding:1pt;"
    "border:1Q solid #111111;gap:2.5px;background:#eeeeee}"
    "a{display:block}.first{width:1cm;height:3mm;margin-left:1mm;margin-top:1pt;"
    "background:#aa0000}.second{width:1pc;height:9pt;margin-left:1Q;background:#0000aa}"
    ".absolute{position:absolute;left:0.5625pc;top:3.75pt;width:0.25in;height:0.5pc;"
    "background:#008800}</style>"
    "<div class=outer><div class=box><a class=first href=first></a>"
    "<a class=second href=second></a></div><a class=absolute href=absolute></a></div>";

static void geometry_check(int zoom, int scale) {
    int width = 110 * zoom, height = 25 * zoom;
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, geometry, strlen(geometry)) &&
           !sb_view_layout(view, width) && !sb_view_set_zoom(view, zoom * 100));
    int stride = width * scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int second_start = 48 * zoom - (zoom == 2);
    int second_end = second_start + 16 * zoom;
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int logical_x = x / scale;
        int dx = logical_x / zoom, dy = y / scale / zoom;
        uint32_t expected = 0xffffff;
        if (x >= width * scale) expected = 0xaaaaaaaa;
        else if (dx < 100 && dy < 20) {
            expected = (dx == 0 || dx == 99 || dy == 0 || dy == 19) ? 0x111111 : 0xeeeeee;
            if (dx >= 6 && dx < 44 && dy >= 3 && dy < 14) expected = 0xaa0000;
            if (logical_x >= second_start && logical_x < second_end && dy >= 2 && dy < 14)
                expected = 0x0000aa;
            if (dx >= 9 && dx < 33 && dy >= 5 && dy < 13) expected = 0x008800;
        }
        assert(pixels[(size_t)y * stride + x] == expected);
    }
    const int x[] = {7, 10, 33, 50};
    const int y[] = {4, 6, 6, 3};
    const char *href[] = {"first", "absolute", "first", "second"};
    for (size_t i = 0; i < sizeof x / sizeof x[0]; ++i) {
        size_t hit = sb_view_link_at(view, x[i] * zoom, y[i] * zoom);
        assert(hit && !strcmp(sb_view_link_href(view, hit), href[i]));
    }
    assert(!sb_view_link_at(view, 3 * zoom, 3 * zoom));
    assert(!sb_view_link_at(view, second_start - 1, 3 * zoom));
    size_t second = sb_view_link_at(view, second_start, 3 * zoom);
    assert(second && !strcmp(sb_view_link_href(view, second), "second"));
    assert(sb_view_link_at(view, second_end - 1, 3 * zoom) == second);
    assert(!sb_view_link_at(view, second_end, 3 * zoom));
    free(pixels);
    sb_view_destroy(view);
}

/* 1.005in is exactly 96.48 CSS px. These viewports straddle that threshold,
 * including 96.5 CSS px at 200% and 96.8 CSS px at 125% zoom. */
static void media_check(int zoom, int width, int matches, int scale) {
    const char page[] =
        "<style>body{margin:0;background:white}a{display:block;width:1pc;height:12pt;"
        "background:#aa0000}@media (min-width:1.005in){a{background:#008800}}</style>"
        "<a href=sample></a>";
    int height = 30 * zoom / 100;
    int side = (16 * zoom + 50) / 100;
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) &&
           !sb_view_layout(view, width) && !sb_view_set_zoom(view, zoom));
    int stride = width * scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        uint32_t expected = x >= width * scale ? 0xaaaaaaaa :
            x < side * scale && y < side * scale ? (matches ? 0x008800 : 0xaa0000) : 0xffffff;
        assert(pixels[(size_t)y * stride + x] == expected);
    }
    size_t hit = sb_view_link_at(view, side / 2, side / 2);
    assert(hit && !strcmp(sb_view_link_href(view, hit), "sample"));
    assert(!sb_view_link_at(view, side, side / 2));
    free(pixels);
    sb_view_destroy(view);
}

/* Centering retains half-pixel geometry until zoom: 15px spare becomes
 * 8px at 100% and 15px at 200%. An oversized item tests negative halves. */
static void center_check(int kind, int overflow, int zoom, int scale) {
    char page[1024];
    int extent = overflow ? 12 : 30;
    char grid_mode[160];
    int grid_length = snprintf(grid_mode, sizeof grid_mode,
        "display:grid;grid-template-columns:%dpx;grid-template-rows:%dpx;"
        "align-items:center;justify-items:center", extent, extent);
    assert(grid_length > 0 && (size_t)grid_length < sizeof grid_mode);
    const char *mode = kind == 0 ? "display:flex;flex-direction:row;justify-content:center;align-items:center" :
                       kind == 1 ? "display:flex;flex-direction:column;justify-content:center;align-items:center" : grid_mode;
    int n = snprintf(page, sizeof page,
        "<style>body{margin:0;background:white}.wrap{padding:10px}"
        ".box{%s;width:%dpx;height:%dpx;overflow:hidden;background:#eeeeee}"
        "a{display:block;width:11.25pt;height:15px;flex:0 0 15px;background:#0000aa}"
        "span{display:block;width:3px;height:3px;background:#008800}</style>"
        "<div class=wrap><div class=box><a href=one><span></span></a></div></div>",
        mode, extent, extent);
    assert(n > 0 && (size_t)n < sizeof page);
    int width = 55 * zoom, height = 55 * zoom;
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, (size_t)n) && !sb_view_layout(view, width) &&
           !sb_view_set_zoom(view, zoom * 100));
    int stride = width * scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int origin = 10 * zoom, end = origin + extent * zoom;
    int offset = overflow ? (zoom == 1 ? -1 : -3) : (zoom == 1 ? 8 : 15);
    int item = origin + offset, item_end = item + 15 * zoom;
    int marker_end = item + 3 * zoom;
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / scale, dy = y / scale;
        uint32_t expected = 0xffffff;
        if (x >= width * scale) expected = 0xaaaaaaaa;
        else if (dx >= origin && dx < end && dy >= origin && dy < end) {
            expected = 0xeeeeee;
            if (dx >= item && dx < item_end && dy >= item && dy < item_end) {
                expected = 0x0000aa;
                if (dx < marker_end && dy < marker_end) expected = 0x008800;
            }
        }
        assert(pixels[(size_t)y * stride + x] == expected);
    }
    int hit_xy = overflow ? origin : item;
    size_t hit = sb_view_link_at(view, hit_xy, hit_xy);
    assert(hit && !strcmp(sb_view_link_href(view, hit), "one"));
    assert(!sb_view_link_at(view, origin - 1, origin));
    if (!overflow) assert(!sb_view_link_at(view, origin, origin));
    else assert(!sb_view_link_at(view, end, origin));
    free(pixels);
    sb_view_destroy(view);
}

int main(void) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) geometry_check(zoom, scale);
    for (int kind = 0; kind < 3; ++kind)
        for (int overflow = 0; overflow <= 1; ++overflow)
            for (int zoom = 1; zoom <= 2; ++zoom)
                for (int scale = 1; scale <= 2; ++scale) center_check(kind, overflow, zoom, scale);
    const struct { int zoom, width, matches; } cases[] = {
        {100, 96, 0}, {100, 97, 1}, {125, 120, 0}, {125, 121, 1},
        {200, 192, 0}, {200, 193, 1}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        for (int scale = 1; scale <= 2; ++scale)
            media_check(cases[i].zoom, cases[i].width, cases[i].matches, scale);
    puts("absolute length unit pixels passed");
    return 0;
}
