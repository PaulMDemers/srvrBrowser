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
    const int one[4] = {1, 2, 3, 4}, orderm[4] = {2, 4, 2, 4}, orderp[4] = {2, 4, 2, 9},
              zero[4] = {0, 0, 0, 0};
    const int prioritym[4] = {2, 4, 2, 8}, priorityp[4] = {2, 4, 2, 9};
    const int all9[4] = {9, 9, 9, 9}, three[4] = {1, 2, 3, 2};
    const char html[] =
        "<style>body{margin:0}"
        "#one{--s:1px 2px 3px 4px;margin:var(--s);padding:var(--s)}"
        "#order{--s:2px 4px;margin-left:8px;margin:var(--s);padding:var(--s);padding-left:9px}"
        "#invalid{margin:9px;padding:9px;margin:var(--missing);padding:var(--missing)}"
        "#priority{--s:2px 4px;margin-left:8px!important;margin:var(--s);"
        "padding:var(--s);padding-left:9px!important}"
        "#malformed{margin:9px;padding:9px;margin:var(nope);padding:var(nope)}"
        "#mixed{margin:9px;padding:9px;margin:var(--x,initial 3px);padding:var(--x,initial 3px)}"
        "#three{margin:1px var(--x,2px 3px);padding:1px var(--x,2px 3px)}"
        "#parent{margin:9px;padding:9px}#inherit{margin:var(--x,inherit);padding:var(--x,inherit)}"
        "</style><div id=one></div><div id=order></div><div id=invalid></div><div id=priority></div>"
        "<div id=malformed></div><div id=mixed></div><div id=three></div><div id=parent><div id=inherit></div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    sides(view, "one", one, one);
    sides(view, "order", orderm, orderp);
    sides(view, "invalid", zero, zero);
    sides(view, "priority", prioritym, priorityp);
    sides(view, "malformed", all9, all9);
    sides(view, "mixed", zero, zero);
    sides(view, "three", three, three);
    sides(view, "inherit", all9, all9);
    sb_view_destroy(view);
    const char page[] =
        "<style>body{margin:0;background:white}.box{--m:10px;--p:6px;"
        "width:20px;height:20px;margin:0 0 0 var(--m);padding:0 0 0 var(--p);background:green}"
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
    puts("custom property spacing shorthands passed");
}
