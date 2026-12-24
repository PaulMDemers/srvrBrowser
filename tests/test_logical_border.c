#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { WIDTH = 40, HEIGHT = 24, MAX_SCALE = 4 };

static size_t node_id(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing fixture node");
    return 0;
}

static void sample(const uint32_t *pixels, int stride, int scale, int x, int y, uint32_t expected) {
    uint32_t actual = pixels[y * scale * stride + x * scale];
    if (actual != expected)
        fprintf(stderr, "pixel (%d,%d) got #%06x expected #%06x\n", x, y, actual, expected);
    assert(actual == expected);
}

/* Chrome paints these four horizontal LTR logical edges like the physical
 * top/right/bottom/left control, including after the class update. */
static void longhands(void) {
    const char html[] = "<style>body{margin:0;color:black}"
        "#box{width:20px;height:10px;background:yellow;--left:4px;--edge:green;"
        "border-block-start-width:1px;border-block-start-style:solid;border-block-start-color:red;"
        "border-inline-end-width:2px;border-inline-end-style:solid;border-inline-end-color:var(--edge);"
        "border-block-end-width:3px;border-block-end-style:solid;border-block-end-color:blue;"
        "border-inline-start-width:var(--left)!important;border-inline-start-style:solid;"
        "border-inline-start-color:currentColor;border-left-width:1px}"
        "#box.wide{--left:6px;--edge:blue}</style><div id=box></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, WIDTH));
    size_t box = node_id(view, "box");
    for (int state = 0; state < 3; ++state) {
        if (state) assert(!sb_document_update(view, box, state == 1 ? "wide" : "", NULL));
        int left = state == 1 ? 6 : 4;
        uint32_t right = state == 1 ? 0x0000ff : 0x008000;
        for (int zoom = 1; zoom <= 2; ++zoom) for (int density = 1; density <= 2; ++density) {
            assert(!sb_view_set_zoom(view, 100 * zoom) && !sb_view_layout(view, WIDTH * zoom));
            const sb_style *style = &view->doc.nodes[box].style;
            if (sb_border_width(style, 0) != 1 || sb_border_width(style, 1) != 2 ||
                sb_border_width(style, 2) != 3 || sb_border_width(style, 3) != left)
                fprintf(stderr, "state %d zoom %d widths %d %d %d %d\n", state, zoom,
                        sb_border_width(style, 0), sb_border_width(style, 1),
                        sb_border_width(style, 2), sb_border_width(style, 3));
            assert(sb_border_width(style, 0) == 1 && sb_border_width(style, 1) == 2 &&
                   sb_border_width(style, 2) == 3 && sb_border_width(style, 3) == left);
            int scale = zoom * density, stride = WIDTH * scale;
            uint32_t pixels[WIDTH * HEIGHT * MAX_SCALE * MAX_SCALE];
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH * zoom, HEIGHT * zoom, stride, density));
            assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,WIDTH * zoom,HEIGHT * zoom}, 0));
            sample(pixels, stride, scale, left + 10, 0, 0xff0000);
            sample(pixels, stride, scale, left + 20, 6, right);
            sample(pixels, stride, scale, left + 10, 12, 0x0000ff);
            sample(pixels, stride, scale, 1, 6, 0x000000);
            sample(pixels, stride, scale, left + 10, 6, 0xffff00);
            sample(pixels, stride, scale, left + 22, 6, 0xffffff);
        }
    }
    sb_view_destroy(view);
}

static void invalid_longhands(void) {
    const char html[] = "<style>body{margin:0}#box{width:20px;height:10px;background:yellow;color:blue;"
        "border:2px solid red;border-block-start-width:5px;border-top-width:2px;"
        "border-inline-start-width:var(--missing);border-inline-end-style:var(--missing);"
        "border-block-end-color:var(--missing)}</style><div id=box></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, WIDTH));
    size_t box = node_id(view, "box");
    for (int zoom = 1; zoom <= 2; ++zoom) for (int density = 1; density <= 2; ++density) {
        assert(!sb_view_set_zoom(view, 100 * zoom) && !sb_view_layout(view, WIDTH * zoom));
        const sb_style *style = &view->doc.nodes[box].style;
        assert(sb_border_width(style, 0) == 2 && sb_border_width(style, 1) == 0 &&
               sb_border_width(style, 2) == 2 && sb_border_width(style, 3) == 3);
        int scale = zoom * density, stride = WIDTH * scale;
        uint32_t pixels[WIDTH * HEIGHT * MAX_SCALE * MAX_SCALE];
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH * zoom, HEIGHT * zoom, stride, density));
        assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,WIDTH * zoom,HEIGHT * zoom}, 0));
        sample(pixels, stride, scale, 10, 0, 0xff0000);
        sample(pixels, stride, scale, 1, 6, 0xff0000);
        sample(pixels, stride, scale, 10, 12, 0x0000ff);
        sample(pixels, stride, scale, 23, 6, 0xffffff);
    }
    sb_view_destroy(view);
}

int main(void) {
    longhands();
    invalid_longhands();
    puts("logical border checks passed");
}
