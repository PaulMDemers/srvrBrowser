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

static void check(const char *value, int x, int y) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{--pos:%s}#fixed{object-position:%s}#variable{object-position:var(--pos)}</style>"
        "<div id=fixed></div><div id=variable></div>", value, value);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 100));
    const sb_style *a = &view->doc.nodes[index_of(view, "fixed")].style;
    const sb_style *b = &view->doc.nodes[index_of(view, "variable")].style;
    if (a->object_x != x || a->object_y != y || b->object_x != x || b->object_y != y)
        fprintf(stderr, "%s fixed %d/%d var %d/%d expected %d/%d\n", value,
                a->object_x, a->object_y, b->object_x, b->object_y, x, y);
    assert(a->object_x == x && a->object_y == y);
    assert(b->object_x == x && b->object_y == y);
    sb_view_destroy(view);
}

static void paint(sb_view *view, int changed, int zoom, int density) {
    int scale = zoom / 100;
    int width = 30 * scale;
    int stride = width * density;
    int unit = scale * density;
    size_t count = (size_t)stride * width * density;
    uint32_t *pixels = calloc(count, sizeof *pixels);
    assert(pixels);
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, width, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, width}, 0));
    assert(pixels[(size_t)5 * unit * stride + 2 * unit] == (changed ? 0xff0000 : 0xffffff));
    assert(pixels[(size_t)5 * unit * stride + 6 * unit] == (changed ? 0xff0000 : 0x0000ff));
    assert(pixels[(size_t)16 * unit * stride + 6 * unit] == (changed ? 0xff0000 : 0xffffff));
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
        node.style.object_x = side * 100000;
        uint32_t pixel = 0;
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, &pixel, 1, 1, 1, 1));
        assert(!sb_srvrui_paint(&view, &canvas, (struct desk_rect){0, 0, 1, 1}, 0));
        assert(pixel == 0xffffff);
    }
}

int main(void) {
    check("-25.5% 125.25%", -7550, 7525);
    check("+.5% -0.25%", -4950, -5025);
    check("right -25.5% bottom 125.25%", 7550, -7525);
    check("left 33.33% top 66.67%", -1667, 1667);
    check("1000% -1000%", 95000, -105000);
    check("-0.00% +100.00%", -5000, 5000);
    extreme_mapping();
    const char html[] = "<style>body{margin:0}.parent{--pos:-25.5% 125.5%}.changed{--pos:0% 0%}"
        "img{display:block;width:20px;height:20px;object-fit:none;object-position:var(--pos)}</style>"
        "<div id=parent class=parent><img id=image src=x></div>";
    uint32_t source[40 * 40];
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 40; ++x)
            source[y * 40 + x] = y < 20 ? (x < 20 ? 0xff0000 : 0x008000) :
                                                       (x < 20 ? 0x0000ff : 0xffff00);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)));
    sb_node *image = &view->doc.nodes[index_of(view, "image")];
    image->pixels = source;
    image->image_width = image->image_height = 40;
    size_t parent = index_of(view, "parent");
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, parent, state == 1 ? "parent changed" : "parent", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density) paint(view, state == 1, zoom, density);
    }
    sb_view_destroy(view);

    /* Chrome renders x=1 inside at -7.49%, and outside at -7.51%. */
    const char edge[] = "<style>body{margin:0}.parent{--pos:-7.49% 0%}"
        ".changed{--pos:-7.51% 0%}img{display:block;width:20px;height:20px;"
        "object-fit:none;object-position:var(--pos)}</style>"
        "<div id=parent class=parent><img id=image src=x></div>";
    for (int i = 0; i < 40 * 40; ++i) source[i] = 0xff0000;
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, edge, strlen(edge)));
    image = &view->doc.nodes[index_of(view, "image")];
    image->pixels = source;
    image->image_width = image->image_height = 40;
    parent = index_of(view, "parent");
    for (int state = 0; state < 2; ++state) {
        assert(!sb_document_update(view, parent, state ? "parent changed" : "parent", NULL));
        assert(!sb_view_layout(view, 30));
        for (int density = 1; density <= 2; ++density) {
            int stride = 30 * density;
            uint32_t *pixels = calloc((size_t)stride * 30 * density, sizeof *pixels);
            assert(pixels);
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas, pixels, 30, 30, stride, density));
            assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, 30, 30}, 0));
            assert(pixels[(size_t)5 * density * stride + density] == (state ? 0xffffff : 0xff0000));
            assert(pixels[(size_t)5 * density * stride + 2 * density] == 0xff0000);
            free(pixels);
        }
    }
    sb_view_destroy(view);
    puts("fractional object position passed");
}
