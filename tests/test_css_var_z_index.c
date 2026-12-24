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

static void same(sb_view *view, const char *actual, const char *expected) {
    const sb_style *a = &view->doc.nodes[index_of(view, actual)].style;
    const sb_style *b = &view->doc.nodes[index_of(view, expected)].style;
    if (a->z_index_set != b->z_index_set || a->z_index != b->z_index)
        fprintf(stderr, "%s z-index %d/%d vs %s %d/%d\n", actual, a->z_index_set, a->z_index,
                expected, b->z_index_set, b->z_index);
    assert(a->z_index_set == b->z_index_set && a->z_index == b->z_index);
}

static void frame(sb_view *view, int zero, int zoom, int density) {
    int width = zoom;
    int height = 60 * zoom / 100;
    int scale = zoom / 100;
    int stride = width * density;
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    for (int y = 0; y < height * density; ++y) {
        for (int x = 0; x < width * density; ++x) {
            int px = x / (scale * density), py = y / (scale * density);
            bool red = px >= 20 && px < 40 && py >= 10 && py < 30;
            bool blue = px >= 10 && px < 40 && py >= 15 && py < 25;
            uint32_t expected = (blue && (zero || !red)) ? 0x0000ff : red ? 0xff0000 : 0xffffff;
            assert(pixels[(size_t)y * stride + x] == expected);
            if (density == 1) {
                size_t hit = sb_view_link_at(view, x, y);
                if (blue && (zero || !red)) assert(hit && !strcmp(sb_view_link_href(view, hit), "behind"));
                else assert(!hit);
            }
        }
    }
    free(pixels);
}

int main(void) {
    const char html[] = "<style>body{--v:-2;--max:2147483647;--min:-2147483648}"
        "#ref{z-index:-2}#auto{z-index:auto}#zero{z-index:0}"
        "#var{z-index:var(--v)}#fallback{z-index:var(--missing,-2)}"
        "#varAfter{z-index:7;z-index:var(--v)}#normalAfter{z-index:var(--v);z-index:-2}"
        "#priority{z-index:var(--v)!important;z-index:7}#fixedPriority{z-index:-2!important;z-index:var(--missing)}"
        "#invalid{z-index:7;z-index:var(--missing)}#bad{z-index:7;z-index:var(--v)px}"
        "#malformed{z-index:-2;z-index:var(nope)}#initial{z-index:var(--missing,initial)}"
        "#unset{z-index:var(--missing,unset)}#zeroVar{z-index:var(--missing,0)}"
        "#max{z-index:var(--max)}#maxRef{z-index:2147483647}#min{z-index:var(--min)}"
        "#minRef{z-index:-2147483648}#saturated{z-index:var(--missing,99999999999999999)}"
        "#parent{z-index:7}#inherit{z-index:var(--missing,inherit)}"
        "#stale{z-index:inherit;z-index:var(--v)}"
        "</style><div id=ref></div><div id=auto></div><div id=zero></div><div id=var></div>"
        "<div id=fallback></div><div id=varAfter></div><div id=normalAfter></div><div id=priority></div>"
        "<div id=fixedPriority></div><div id=invalid></div><div id=bad></div><div id=malformed></div>"
        "<div id=initial></div><div id=unset></div><div id=zeroVar></div><div id=max></div><div id=maxRef></div>"
        "<div id=min></div><div id=minRef></div><div id=saturated></div><div id=stale></div>"
        "<div id=parent><div id=inherit></div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    same(view, "var", "ref");
    same(view, "fallback", "ref");
    same(view, "varAfter", "ref");
    same(view, "normalAfter", "ref");
    same(view, "priority", "ref");
    same(view, "fixedPriority", "ref");
    same(view, "stale", "ref");
    same(view, "invalid", "auto");
    same(view, "bad", "auto");
    same(view, "initial", "auto");
    same(view, "unset", "auto");
    same(view, "zeroVar", "zero");
    same(view, "malformed", "ref");
    same(view, "max", "maxRef");
    same(view, "min", "minRef");
    same(view, "saturated", "maxRef");
    same(view, "inherit", "parent");
    sb_view_destroy(view);

    const char page[] = "<style>body{margin:0;background:white}.parent{position:relative;left:20px;top:10px;"
        "width:20px;height:20px;background:red;--z:auto;z-index:var(--z)}.zero{--z:0}"
        ".child{position:absolute;display:block;left:-10px;top:5px;width:30px;height:10px;"
        "z-index:-1;background:blue}</style><div id=parent class=parent>"
        "<a class=child href=behind></a></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 100));
    size_t parent = index_of(view, "parent");
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, parent, state == 1 ? "parent zero" : "parent", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density) frame(view, state == 1, zoom, density);
    }
    sb_view_destroy(view);
    puts("custom property z-index passed");
}
