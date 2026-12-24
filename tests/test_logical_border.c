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

static void shorthand_case(const char *rules, const int widths[4], const uint32_t colors[4]) {
    char html[2048];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#box{width:20px;height:10px;background:yellow;color:blue;%s}</style>"
        "<div id=box></div>", rules);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, WIDTH));
    size_t box = node_id(view, "box");
    for (int zoom = 1; zoom <= 2; ++zoom) for (int density = 1; density <= 2; ++density) {
        assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, WIDTH * zoom));
        const sb_style *style = &view->doc.nodes[box].style;
        for (int side = 0; side < 4; ++side) {
            if (sb_border_width(style, side) != widths[side])
                fprintf(stderr, "%s side %d width %d expected %d\n", rules, side,
                        sb_border_width(style, side), widths[side]);
            assert(sb_border_width(style, side) == widths[side]);
        }
        int scale = zoom * density, stride = WIDTH * scale, left = widths[3], top = widths[0];
        uint32_t pixels[WIDTH * HEIGHT * MAX_SCALE * MAX_SCALE];
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH * zoom, HEIGHT * zoom, stride, density));
        assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,WIDTH * zoom,HEIGHT * zoom}, 0));
        if (widths[0]) sample(pixels, stride, scale, left + 10, 0, colors[0]);
        if (widths[1]) sample(pixels, stride, scale, left + 20, top + 5, colors[1]);
        if (widths[2]) sample(pixels, stride, scale, left + 10, top + 10, colors[2]);
        if (widths[3]) sample(pixels, stride, scale, 0, top + 5, colors[3]);
        sample(pixels, stride, scale, left + 10, top + 5, 0xffff00);
        sample(pixels, stride, scale, left + 20 + widths[1], top + 5, 0xffffff);
    }
    sb_view_destroy(view);
}

/* Each sample checks physical geometry and painted edge colors. */
static void shorthands(void) {
    const int sides[] = {1,2,3,4};
    const uint32_t colors[] = {0xff0000,0x008000,0x0000ff,0x000000};
    shorthand_case("border-inline-width:4px 2px;border-block-width:1px 3px;"
                   "border-inline-style:solid;border-block-style:solid;"
                   "border-inline-color:black green;border-block-color:red blue", sides, colors);
    shorthand_case("border-inline-start:4px solid black;border-inline-end:2px solid green;"
                   "border-block-start:1px solid red;border-block-end:3px solid blue", sides, colors);
    const int both[] = {2,4,2,4};
    const uint32_t paired[] = {0xff0000,0x000000,0xff0000,0x000000};
    shorthand_case("border-inline:4px solid black;border-block:2px solid red", both, paired);
    const int reset[] = {4,2,4,2};
    const uint32_t reset_colors[] = {0xff0000,0x0000ff,0xff0000,0x0000ff};
    shorthand_case("border:4px solid red;border-inline:2px;border-inline-style:solid", reset, reset_colors);
    const int invalid[] = {0,3,0,3};
    const uint32_t red[] = {0xff0000,0xff0000,0xff0000,0xff0000};
    shorthand_case("border:2px solid red;border-inline-width:var(--missing);border-block:var(--missing)", invalid, red);
    const int priority[] = {1,2,3,6};
    shorthand_case("border:1px solid red;--w:4px 2px;border-inline-width:var(--w);"
                   "border-left-width:6px!important;border-inline-color:black green;"
                   "border-block-color:red blue;border-block-width:1px 3px", priority, colors);
    const int unchanged[] = {2,2,2,2};
    shorthand_case("border:2px solid red;border-inline-width:inherit 2px", unchanged, red);
    const int oneside[] = {2,0,2,2};
    shorthand_case("border:2px solid red;border-inline-style:solid none", oneside, red);
    shorthand_case("--w:4px 2px;--s:solid solid;--c:black green;"
                   "border-inline-width:var(--w);border-inline-style:var(--s);border-inline-color:var(--c);"
                   "border-block:1px solid red;border-block-end:3px solid blue", sides, colors);
    const uint32_t blue_edges[] = {0xff0000,0x0000ff,0xff0000,0x0000ff};
    shorthand_case("border:2px solid red;--c:red bogus;border-inline-color:var(--c)", unchanged, blue_edges);
    shorthand_case("--frame:4px solid black;border-inline:var(--frame);border-block:2px solid red", both, paired);
    const int initial[] = {2,3,2,3};
    shorthand_case("border:2px solid red;border-inline:initial;border-inline-style:solid", initial, blue_edges);
    const uint32_t functional[] = {0x0000ff,0x008000,0x0000ff,0xff0000};
    shorthand_case("border:2px solid blue;--c:rgb(255, 0, 0) green;border-inline-color:var(--c)", unchanged, functional);
    shorthand_case("border-inline-start:var(--edge,4px solid black);border-inline-end:2px solid green;"
                   "border-block-start:1px solid red;border-block-end:3px solid blue", sides, colors);
}

static void shorthand_reflow(void) {
    const char html[] = "<style>body{margin:0}#box{width:20px;height:10px;background:yellow;"
        "--w:4px 2px;--c:black green;border-inline-width:var(--w);border-inline-style:solid;"
        "border-inline-color:var(--c);border-block-start:1px solid red;border-block-end:3px solid blue}"
        "#box.wide{--w:6px 3px;--c:blue red}</style><div id=box></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, WIDTH));
    size_t box = node_id(view, "box");
    for (int state = 0; state < 3; ++state) {
        if (state) assert(!sb_document_update(view, box, state == 1 ? "wide" : "", NULL));
        int left = state == 1 ? 6 : 4, right = state == 1 ? 3 : 2;
        uint32_t left_color = state == 1 ? 0x0000ff : 0x000000;
        uint32_t right_color = state == 1 ? 0xff0000 : 0x008000;
        for (int zoom = 1; zoom <= 2; ++zoom) for (int density = 1; density <= 2; ++density) {
            assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, WIDTH * zoom));
            const sb_style *style = &view->doc.nodes[box].style;
            assert(sb_border_width(style, 0) == 1 && sb_border_width(style, 1) == right &&
                   sb_border_width(style, 2) == 3 && sb_border_width(style, 3) == left);
            int scale = zoom * density, stride = WIDTH * scale;
            uint32_t pixels[WIDTH * HEIGHT * MAX_SCALE * MAX_SCALE];
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH * zoom, HEIGHT * zoom, stride, density));
            assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,WIDTH * zoom,HEIGHT * zoom}, 0));
            sample(pixels, stride, scale, 1, 6, left_color);
            sample(pixels, stride, scale, left + 20, 6, right_color);
            sample(pixels, stride, scale, left + 10, 6, 0xffff00);
        }
    }
    sb_view_destroy(view);
}

int main(void) {
    longhands();
    invalid_longhands();
    shorthands();
    shorthand_reflow();
    puts("logical border checks passed");
}
