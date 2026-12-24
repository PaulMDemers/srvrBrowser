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

static void order_is(sb_view *view, const char *id, int expected) {
    int actual = view->doc.nodes[index_of(view, id)].style.order;
    if (actual != expected) fprintf(stderr, "%s: order %d, expected %d\n", id, actual, expected);
    assert(actual == expected);
}

static void frame(sb_view *view, int changed, int zoom, int density) {
    int scale = zoom / 100;
    int width = 60 * scale;
    int height = 10 * scale;
    int stride = width * density;
    assert(!sb_view_set_zoom(view, zoom));
    assert(!sb_view_layout(view, width));
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    const uint32_t colors[] = {0xff0000, 0x0000ff, 0x008000};
    const char *links[] = {"a", "b", "c"};
    for (int y = 0; y < height * density; ++y) {
        for (int x = 0; x < width * density; ++x) {
            int slot = x / (20 * scale * density);
            int item = changed ? (slot + 1) % 3 : slot;
            assert(pixels[(size_t)y * stride + x] == colors[item]);
            if (density == 1) {
                size_t hit = sb_view_link_at(view, x, y);
                assert(hit && !strcmp(sb_view_link_href(view, hit), links[item]));
            }
        }
    }
    free(pixels);
}

int main(void) {
    const char html[] = "<style>body{--v:-2;order:4}"
        "#variable{order:var(--v)}#fallback{order:var(--missing,3)}"
        "#invalid{order:5;order:var(--missing)}#bad{order:5;order:var(--v)px}"
        "#inherit{order:var(--missing,inherit)}#unset{order:var(--missing,unset)}"
        "#initial{order:var(--missing,initial)}#normalAfter{order:var(--v);order:3}"
        "#varAfter{order:3;order:var(--v)}#important{order:var(--v)!important;order:3}"
        "#fixedImportant{order:3!important;order:var(--v)}"
        "#staleInherit{order:inherit;order:var(--v)}#malformed{order:3;order:var(nope)}"
        "</style><div id=variable></div><div id=fallback></div><div id=invalid></div>"
        "<div id=bad></div><div id=inherit></div><div id=unset></div><div id=initial></div>"
        "<div id=normalAfter></div><div id=varAfter></div><div id=important></div>"
        "<div id=fixedImportant></div><div id=staleInherit></div><div id=malformed></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 60));
    order_is(view, "variable", -2);
    order_is(view, "fallback", 3);
    order_is(view, "invalid", 0);
    order_is(view, "bad", 0);
    order_is(view, "inherit", 4);
    order_is(view, "unset", 0);
    order_is(view, "initial", 0);
    order_is(view, "normalAfter", 3);
    order_is(view, "varAfter", -2);
    order_is(view, "important", -2);
    order_is(view, "fixedImportant", 3);
    order_is(view, "staleInherit", -2);
    order_is(view, "malformed", 3);
    sb_view_destroy(view);

    const char page[] = "<style>body{margin:0}.parent{display:flex;width:60px;--o:0}"
        ".wide{--o:2}.parent a{display:block;width:20px;height:10px}"
        ".a{order:var(--o);background:red}.b{background:blue}.c{background:green}</style>"
        "<div id=parent class=parent><a class=a href=a></a><a class=b href=b></a>"
        "<a class=c href=c></a></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 60));
    size_t parent = index_of(view, "parent");
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) frame(view, 0, zoom, density);
    assert(!sb_document_update(view, parent, "parent wide", NULL));
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) frame(view, 1, zoom, density);
    assert(!sb_document_update(view, parent, "parent", NULL));
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) frame(view, 0, zoom, density);
    sb_view_destroy(view);
    puts("custom property order passed");
}
