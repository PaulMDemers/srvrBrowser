#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t index_of(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id))
            return i;
    assert(!"missing node");
    return 0;
}

static void style(sb_view *view, const char *id, sb_position position, int invisible) {
    const sb_style *actual = &view->doc.nodes[index_of(view, id)].style;
    if (actual->position != position || actual->invisible != invisible)
        fprintf(stderr, "%s: position=%d invisible=%d expected=%d/%d\n", id, actual->position,
                actual->invisible, position, invisible);
    assert(actual->position == position && actual->invisible == invisible);
}

static void check_frame(sb_view *view, int mode, int zoom, int density) {
    int factor = zoom / 100;
    int width = 80 * factor, height = 60 * factor, stride = width * density;
    assert(!sb_view_set_zoom(view, zoom));
    assert(!sb_view_layout(view, width));
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int left = mode == 0 ? 0 : 20, top = mode == 0 ? 0 : 10;
    for (int y = 0; y < height * density; ++y) {
        for (int x = 0; x < width * density; ++x) {
            int px = x / (factor * density), py = y / (factor * density);
            int inside = mode != 3 && px >= left && px < left + 10 && py >= top && py < top + 10;
            assert(pixels[(size_t)y * stride + x] == (inside ? 0x008000 : 0xffffff));
            if (density == 1) {
                size_t hit = sb_view_link_at(view, x, y);
                if (inside)
                    assert(hit && !strcmp(sb_view_link_href(view, hit), "#item"));
                else
                    assert(!hit);
            }
        }
    }
    free(pixels);
}

int main(void) {
    const char html[] =
        "<style>#invalidPos{position:relative;position:var(--missing)}"
        "#parent{visibility:hidden;position:relative}"
        "#invalidVis{visibility:visible;visibility:var(--missing)}"
        "#inheritPos{position:var(--missing,inherit)}#override{visibility:var(--missing,visible)}"
        "#initialVis{visibility:var(--missing,initial)}#unsetVis{visibility:var(--missing,unset)}"
        "#badPos{--x:blue;position:relative;position:var(--x)}"
        "#unsetPos{position:relative;position:var(--missing,unset)}"
        "#priorityPos{position:var(--missing,relative)!important;position:absolute}"
        "#priorityVis{visibility:var(--missing,hidden)!important;visibility:visible}"
        "#malformed{position:relative;position:var(nope);visibility:hidden;visibility:var(nope)}"
        "</style><div id=invalidPos></div><div id=badPos></div><div id=unsetPos></div><div id=priorityPos></div>"
        "<div id=priorityVis></div><div id=malformed></div><div id=parent><div id=invalidVis></div>"
        "<div id=inheritPos></div><div id=override></div><div id=initialVis></div><div id=unsetVis></div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    style(view, "invalidPos", SB_STATIC, 0);
    style(view, "badPos", SB_STATIC, 0);
    style(view, "unsetPos", SB_STATIC, 0);
    style(view, "priorityPos", SB_RELATIVE, 0);
    style(view, "priorityVis", SB_STATIC, 1);
    style(view, "malformed", SB_RELATIVE, 1);
    style(view, "invalidVis", SB_STATIC, 1);
    style(view, "inheritPos", SB_RELATIVE, 1);
    style(view, "override", SB_STATIC, 0);
    style(view, "initialVis", SB_STATIC, 0);
    style(view, "unsetVis", SB_STATIC, 1);
    sb_view_destroy(view);

    const char page[] =
        "<style>body{margin:0;background:white}.parent{position:relative;width:80px;height:60px}"
        ".item{--p:static;--v:visible;position:var(--p);visibility:var(--v);top:10px;left:20px;width:10px;height:10px}"
        ".relative{--p:relative}.absolute{--p:absolute}.hidden{--v:hidden}"
        ".item a{display:block;width:10px;height:10px;background:green}</style>"
        "<div class=parent><div id=item class=item><a href='#item'></a></div></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 80));
    size_t item = index_of(view, "item");
    const char *classes[] = {"item", "item relative", "item absolute", "item absolute hidden", "item"};
    for (int step = 0; step < 5; ++step) {
        if (step)
            assert(!sb_document_update(view, item, classes[step], NULL));
        int mode = step == 4 ? 0 : step;
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density)
                check_frame(view, mode, zoom, density);
    }
    sb_view_destroy(view);

    const char override_page[] =
        "<style>body{margin:0;background:white}.parent{visibility:hidden}"
        ".item{--v:visible;visibility:var(--v);width:10px;height:10px}.hidden{--v:hidden}"
        ".item a{display:block;width:10px;height:10px;background:green}</style>"
        "<div class=parent><div id=item class=item><a href='#item'></a></div></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, override_page, strlen(override_page)) &&
           !sb_view_layout(view, 80));
    item = index_of(view, "item");
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density)
            check_frame(view, 0, zoom, density);
    assert(!sb_document_update(view, item, "item hidden", NULL));
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density)
            check_frame(view, 3, zoom, density);
    sb_view_destroy(view);
    puts("custom property position and visibility passed");
}
