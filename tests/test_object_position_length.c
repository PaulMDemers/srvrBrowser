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
           (changed ? 0xffff00 : 0xffffff));
    assert(pixels[(size_t)scaled(6, zoom) * density * stride + scaled(4, zoom) * density] ==
           (changed ? 0xffff00 : 0xff0000));
    assert(pixels[(size_t)scaled(6, zoom) * density * stride + scaled(15, zoom) * density] ==
           (changed ? 0xffffff : 0xff0000));
    assert(pixels[(size_t)scaled(16, zoom) * density * stride + scaled(4, zoom) * density] ==
           (changed ? 0xffffff : 0xff0000));
    free(pixels);
}

int main(void) {
    const char html[] = "<style>body{--a:-2.5px;--b:5px;--p:bottom 5px right 10px}"
        "#reference{object-position:-2.5px 5px}#var{object-position:var(--a) var(--b)}"
        "#edge{object-position:right 10px bottom 5px}#reverse{object-position:var(--p)}"
        "#zero{object-position:0 0}#zeroRef{object-position:0px 0px}"
        "#single{object-position:10px}#singleRef{object-position:10px center}"
        "#mix{object-position:left 10px}#mixRef{object-position:0% 10px}"
        "#important{object-position:var(--p)!important;object-position:0 0}"
        "#after{object-position:var(--p);object-position:-2.5px 5px}"
        "#invalid{object-position:-2.5px 5px;object-position:var(--missing)}"
        "#reset{object-position:center}#malformed{object-position:-2.5px 5px;object-position:top 10px}"
        "#fallback{object-position:var(--missing,right 10px bottom 5px)}"
        "#parent{object-position:-2.5px 5px}#inherit{object-position:var(--missing,inherit)}"
        "#limit{object-position:32767px -32767px}"
        "#tooBig{object-position:32767px -32767px;object-position:32767.01px 0}"
        "</style><div id=reference></div><div id=var></div><div id=edge></div><div id=reverse></div>"
        "<div id=zero></div><div id=zeroRef></div><div id=single></div><div id=singleRef></div>"
        "<div id=mix></div><div id=mixRef></div><div id=important></div><div id=after></div>"
        "<div id=invalid></div><div id=reset></div><div id=malformed></div><div id=fallback></div>"
        "<div id=parent><div id=inherit></div></div><div id=limit></div><div id=tooBig></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    assert(view->doc.nodes[index_of(view, "reference")].style.object_x != 0);
    same(view, "var", "reference");
    same(view, "reverse", "edge");
    same(view, "zero", "zeroRef");
    same(view, "single", "singleRef");
    same(view, "mix", "mixRef");
    same(view, "important", "edge");
    same(view, "after", "reference");
    same(view, "invalid", "reset");
    same(view, "malformed", "reference");
    same(view, "fallback", "edge");
    same(view, "inherit", "reference");
    same(view, "tooBig", "limit");
    sb_view_destroy(view);

    const char page[] = "<style>body{margin:0}.parent{--pos:-2.5px 5px}"
        ".changed{--pos:right 10px bottom 5px}img{display:block;width:20px;height:20px;"
        "object-fit:none;object-position:var(--pos)}</style>"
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
    puts("object position lengths passed");
}
