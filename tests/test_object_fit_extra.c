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

static int scaled(int value, int zoom) {
    return (value * zoom + 50) / 100;
}

static void paint(sb_view *view, int down, int zoom, int density, int clipped) {
    int width = scaled(100, zoom);
    int height = scaled(70, zoom);
    int stride = width * density;
    size_t count = (size_t)stride * height * density;
    uint32_t *pixels = malloc(count * sizeof *pixels);
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xabcdef;
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    if (clipped) desk_clip(&canvas, (struct desk_rect){scaled(4, zoom), scaled(5, zoom),
                                                       scaled(12, zoom), scaled(11, zoom)});
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    assert(pixels[(size_t)scaled(5, zoom) * density * stride + scaled(4, zoom) * density] ==
           (down ? 0xffffff : 0x0000ff));
    assert(pixels[(size_t)scaled(15, zoom) * density * stride + scaled(4, zoom) * density] ==
           (down ? 0xff0000 : 0x0000ff));
    assert(pixels[(size_t)scaled(15, zoom) * density * stride + scaled(15, zoom) * density] == 0xffff00);
    if (clipped) {
        assert(pixels[(size_t)scaled(4, zoom) * density * stride + scaled(4, zoom) * density] == 0xabcdef);
        assert(pixels[(size_t)scaled(15, zoom) * density * stride + scaled(16, zoom) * density] == 0xabcdef);
    } else {
        assert(pixels[(size_t)scaled(25, zoom) * density * stride + scaled(35, zoom) * density] == 0xffffff);
        assert(pixels[(size_t)scaled(45, zoom) * density * stride + scaled(45, zoom) * density] == 0xff0000);
        assert(pixels[(size_t)scaled(55, zoom) * density * stride + scaled(75, zoom) * density] == 0xffff00);
    }
    free(pixels);
}

int main(void) {
    const char styles[] = "<style>body{--v:none}#none{object-fit:none}#down{object-fit:scale-down}"
        "#var{object-fit:var(--v)}#fallback{object-fit:var(--missing,scale-down)}"
        "#invalid{object-fit:none;object-fit:var(--missing)}#inherit{object-fit:var(--missing,inherit)}"
        "#parent{object-fit:scale-down}#fixed{object-fit:none!important;object-fit:var(--missing,scale-down)}"
        "#after{object-fit:var(--v);object-fit:scale-down}</style>"
        "<div id=none></div><div id=down></div><div id=var></div><div id=fallback></div>"
        "<div id=invalid></div><div id=fixed></div><div id=after></div><div id=parent><div id=inherit></div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, styles, strlen(styles)) && !sb_view_layout(view, 100));
    const sb_style *none = &view->doc.nodes[index_of(view, "none")].style;
    const sb_style *down = &view->doc.nodes[index_of(view, "down")].style;
    assert(none->object_fit != down->object_fit && none->object_fit != SB_FIT_FILL && down->object_fit != SB_FIT_FILL);
    assert(view->doc.nodes[index_of(view, "var")].style.object_fit == none->object_fit);
    assert(view->doc.nodes[index_of(view, "fixed")].style.object_fit == none->object_fit);
    assert(view->doc.nodes[index_of(view, "fallback")].style.object_fit == down->object_fit);
    assert(view->doc.nodes[index_of(view, "after")].style.object_fit == down->object_fit);
    assert(view->doc.nodes[index_of(view, "inherit")].style.object_fit == down->object_fit);
    assert(view->doc.nodes[index_of(view, "invalid")].style.object_fit == SB_FIT_FILL);
    sb_view_destroy(view);

    const char html[] = "<style>body{margin:0}.parent{--fit:none}.changed{--fit:scale-down}"
        "img{display:block;object-fit:var(--fit);object-position:right bottom}"
        ".small{width:20px;height:20px}.large{width:80px;height:40px}</style>"
        "<div id=parent class=parent><img id=small class=small src=x><img id=large class=large src=x></div>";
    uint32_t source[40 * 20];
    const uint32_t colors[] = {0xff0000, 0x008000, 0x0000ff, 0xffff00};
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < 40; ++x) source[y * 40 + x] = colors[x / 10];
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)));
    sb_node *small = &view->doc.nodes[index_of(view, "small")];
    sb_node *large = &view->doc.nodes[index_of(view, "large")];
    small->pixels = large->pixels = source;
    small->image_width = large->image_width = 40;
    small->image_height = large->image_height = 20;
    size_t parent = index_of(view, "parent");
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, parent, state == 1 ? "parent changed" : "parent", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 50)
            for (int density = 1; density <= 2; ++density) {
                paint(view, state == 1, zoom, density, 0);
                paint(view, state == 1, zoom, density, 1);
            }
    }
    sb_view_destroy(view);
    puts("extra object fit modes passed");
}
