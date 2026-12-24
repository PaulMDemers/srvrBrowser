#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static size_t idx(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id))
            return i;
    assert(!"missing node");
    return 0;
}
static void sides(sb_view *view, const char *id, const int m[4], const int p[4]) {
    sb_style *s = &view->doc.nodes[idx(view, id)].style;
    for (int i = 0; i < 4; ++i) {
        if (s->margin[i] != m[i] || s->padding[i] != p[i])
            fprintf(stderr, "%s side %d: margin=%d padding=%d expected=%d,%d\n", id, i, s->margin[i],
                    s->padding[i], m[i], p[i]);
        assert(s->margin[i] == m[i] && s->padding[i] == p[i]);
    }
}
static void paint(sb_view *view, int zoom, int density, int left, int width) {
    int z = zoom / 100, w = 80 * z, h = 40 * z, stride = w * density;
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, w));
    uint32_t *pixels = calloc((size_t)stride * h * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, w, h}, 0));
    for (int y = 0; y < h * density; ++y)
        for (int x = 0; x < w * density; ++x) {
            int px = x / (z * density), py = y / (z * density);
            assert(pixels[y * stride + x] ==
                   (px >= left && px < left + width && py < 20 ? 0x008000 : 0xffffff));
        }
    free(pixels);
}
int main(void) {
    const int zero[4] = {0, 0, 0, 0}, fullm[4] = {1, 2, 3, 4}, fullp[4] = {5, 6, 7, 8};
    const int beforem[4] = {1, 1, 1, 5}, beforep[4] = {2, 2, 2, 7};
    const int afterm[4] = {1, 1, 1, 1}, afterp[4] = {2, 2, 2, 2};
    const int inheritm[4] = {0, 0, 0, 9}, inheritp[4] = {0, 0, 0, 7};
    const int signedm[4] = {0, 0, 0, -4};
    const char html[] =
        "<style>body{margin:0}#full{--a:1px;--b:2px;--c:3px;--d:4px;"
        "--e:5px;--f:6px;--g:7px;--h:8px;margin-top:var(--a);margin-right:var(--b);"
        "margin-bottom:var(--c);margin-left:var(--d);padding-top:var(--e);padding-right:var(--f);"
        "padding-bottom:var(--g);padding-left:var(--h)}"
        "#before{margin:1px;padding:2px;margin-left:var(--missing,5px);padding-left:var(--missing,7px)}"
        "#after{margin-left:var(--missing,5px);padding-left:var(--missing,7px);margin:1px;padding:2px}"
        "#invalid{margin-left:9px;margin-left:var(--missing);padding-left:9px;padding-left:var(--missing)}"
        "#parent{margin-left:9px;padding-left:7px}"
        "#inherit{margin-left:var(--missing,inherit);padding-left:var(--missing,inherit)}"
        "#signed{--n:-4px;margin-left:var(--n);padding-left:9px;padding-left:var(--n)}"
        "#percent{margin-left:var(--m,-10%);padding-right:var(--p,5%)}"
        "#priority{margin:1px!important;padding:2px!important;margin-left:var(--m,5px);padding-left:var(--p,7px)}"
        "</style><div id=full></div><div id=before></div><div id=after></div><div id=invalid></div>"
        "<div id=parent><div id=inherit></div></div><div id=signed></div><div id=percent></div><div id=priority></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    sides(view, "full", fullm, fullp);
    sides(view, "before", beforem, beforep);
    sides(view, "after", afterm, afterp);
    sides(view, "invalid", zero, zero);
    sides(view, "inherit", inheritm, inheritp);
    sides(view, "signed", signedm, zero);
    sides(view, "priority", afterm, afterp);
    sb_style *percent = &view->doc.nodes[idx(view, "percent")].style;

    assert(percent->margin_percent == 8 && percent->margin[3] == -10 && percent->padding[1] == -5);
    sb_view_destroy(view);
    const char page[] = "<style>body{margin:0;background:white}.box{--m:10px;--p:6px;"
                        "width:20px;height:20px;margin-left:var(--m);padding-left:var(--p);background:green}"
                        ".wide{--m:20px;--p:12px}</style><div id=box class=box></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 80));
    size_t box = idx(view, "box");
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density)
            paint(view, zoom, density, 10, 26);
    assert(!sb_document_update(view, box, "box wide", NULL));
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density)
            paint(view, zoom, density, 20, 32);
    assert(!sb_document_update(view, box, "box", NULL));
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density)
            paint(view, zoom, density, 10, 26);
    sb_view_destroy(view);
    puts("custom property spacing longhands passed");
}
