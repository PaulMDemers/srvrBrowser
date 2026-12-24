#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t index_of(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i) {
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    }
    assert(!"missing node");
    return 0;
}

static void same(sb_view *view, const char *a, const char *b) {
    const sb_style *left = &view->doc.nodes[index_of(view, a)].style;
    const sb_style *right = &view->doc.nodes[index_of(view, b)].style;
    if (left->object_x != right->object_x || left->object_y != right->object_y)
        fprintf(stderr, "%s %d/%d vs %s %d/%d\n", a, left->object_x, left->object_y,
                b, right->object_x, right->object_y);
    assert(left->object_x == right->object_x && left->object_y == right->object_y);
}

static int scaled(int value, int zoom) {
    return (value * zoom + 50) / 100;
}

static void paint(sb_view *view, int changed, int zoom, int density) {
    int width = scaled(30, zoom);
    int stride = width * density;
    uint32_t *pixels = calloc((size_t)stride * width * density, sizeof *pixels);
    assert(pixels && !sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, width, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, width}, 0));
    assert(pixels[(size_t)scaled(2, zoom) * density * stride + scaled(4, zoom) * density] ==
           (changed ? 0xffffff : 0x0000ff));
    assert(pixels[(size_t)scaled(6, zoom) * density * stride + scaled(4, zoom) * density] ==
           (changed ? 0xff0000 : 0x0000ff));
    assert(pixels[(size_t)scaled(6, zoom) * density * stride + scaled(15, zoom) * density] ==
           (changed ? 0x008000 : 0xffff00));
    assert(pixels[(size_t)scaled(16, zoom) * density * stride + scaled(4, zoom) * density] ==
           (changed ? 0xff0000 : 0xffffff));
    free(pixels);
}

static void extreme_mapping(void) {
    uint32_t source = 0xff0000;
    sb_node node = {.pixels = &source, .image_width = INT_MAX, .image_height = 1};
    node.style.object_fit = SB_FIT_COVER;
    sb_command image = {.op = SB_IMAGE, .w = 1, .h = INT_MAX};
    sb_view view = {.doc = {.nodes = &node, .count = 1},
                    .layout = {.commands = &image, .count = 1, .width = 1}};
    for (int side = -1; side <= 1; side += 2) {
        int percent = side * SB_CALC_PERCENT;
        int pixels = side > 0 ? 1023 : -1024;
        node.style.object_x = -(SB_CALC_BASE + (percent + SB_CALC_PERCENT) *
                                (2 * SB_SIGNED_CALC_PX) + pixels + SB_SIGNED_CALC_PX);
        uint32_t pixel = 0;
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, &pixel, 1, 1, 1, 1));
        assert(!sb_srvrui_paint(&view, &canvas, (struct desk_rect){0, 0, 1, 1}, 0));
        assert(pixel == 0xffffff);
    }
}

int main(void) {
    const char html[] = "<style>body{--x:5px;--y:5px}"
        "#ref{object-position:calc(50% + 5px) calc(100% - 5px)}"
        "#var{object-position:calc(50% + var(--x)) calc(100% - var(--y))}"
        "#nested{object-position:calc(25% * 2 + 5px) calc(50% * 2 - 5px)}"
        "#fallback{object-position:calc(50% + var(--missing,5px)) calc(100% - 5px)}"
        "#important{object-position:calc(50% + var(--x)) calc(100% - 5px)!important;object-position:center}"
        "#after{object-position:var(--missing);object-position:calc(50% + 5px) calc(100% - 5px)}"
        "#invalid{object-position:calc(50% + 5px) calc(100% - 5px);object-position:calc(50% + var(--missing)) 0}"
        "#plainCalc{object-position:calc(10px) calc(-5px)}#plain{object-position:10px -5px}"
        "#limit{object-position:calc(1000% + 1023px) calc(-1000% - 1024px)}"
        "#tooBig{object-position:calc(1000% + 1023px) calc(-1000% - 1024px);"
        "object-position:calc(50% + 1024px) 0}"
        "#invalidTokens{object-position:calc(50% + 5px) calc(100% - 5px);"
        "object-position:calc(50%+5px) 0}"
        "#reset{object-position:center}#parent{object-position:calc(50% + 5px) calc(100% - 5px)}"
        "#inherit{object-position:var(--missing,inherit)}"
        "</style><div id=ref></div><div id=var></div><div id=nested></div><div id=fallback></div>"
        "<div id=important></div><div id=after></div><div id=invalid></div><div id=reset></div>"
        "<div id=parent><div id=inherit></div></div><div id=plainCalc></div><div id=plain></div>"
        "<div id=limit></div><div id=tooBig></div><div id=invalidTokens></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    assert(view->doc.nodes[index_of(view, "ref")].style.object_x != 0);
    same(view, "var", "ref");
    same(view, "nested", "ref");
    same(view, "fallback", "ref");
    same(view, "important", "ref");
    same(view, "after", "ref");
    same(view, "invalid", "reset");
    same(view, "inherit", "ref");
    same(view, "plainCalc", "plain");
    same(view, "tooBig", "limit");
    same(view, "invalidTokens", "ref");
    sb_view_destroy(view);
    extreme_mapping();

    const char page[] = "<style>body{margin:0}.parent{--x:5px;--y:5px;"
        "--pos:calc(50% + var(--x)) calc(100% - var(--y))}"
        ".changed{--pos:right calc(50% + 5px) bottom calc(100% - 5px)}"
        "img{display:block;width:20px;height:20px;object-fit:none;object-position:var(--pos)}</style>"
        "<div id=parent class=parent><img id=image src=x></div>";
    uint32_t source[40 * 40];
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 40; ++x)
            source[y * 40 + x] = y < 20 ? (x < 20 ? 0xff0000 : 0x008000) :
                                                       (x < 20 ? 0x0000ff : 0xffff00);
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)));
    sb_node *image = &view->doc.nodes[index_of(view, "image")];
    image->pixels = source;
    image->image_width = image->image_height = 40;
    size_t parent = index_of(view, "parent");
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, parent, state == 1 ? "parent changed" : "parent", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 50)
            for (int density = 1; density <= 2; ++density) paint(view, state == 1, zoom, density);
    }
    sb_view_destroy(view);
    puts("object position calculations passed");
}
