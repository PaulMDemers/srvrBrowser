#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static size_t index_of(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id))
            return i;
    assert(!"missing node");
    return 0;
}
static void sizes(sb_view *view, const char *id, int w, int h, int minw, int maxw, int minh, int maxh) {
    sb_style *s = &view->doc.nodes[index_of(view, id)].style;
    if (s->width != w || s->height != h || s->min_width != minw || s->max_width != maxw ||
        s->min_height != minh || s->max_height != maxh)
        fprintf(stderr, "%s got %d,%d,%d,%d,%d,%d expected %d,%d,%d,%d,%d,%d\n", id, s->width, s->height,
                s->min_width, s->max_width, s->min_height, s->max_height, w, h, minw, maxw, minh, maxh);
    assert(s->width == w && s->height == h && s->min_width == minw && s->max_width == maxw &&
           s->min_height == minh && s->max_height == maxh);
}
static void paint(sb_view *view, int width, int height, int scale) {
    uint32_t pixels[100 * 60 * 4] = {0};
    struct desk_canvas canvas;
    int stride = 100 * scale;
    assert(!desk_canvas_init_scaled(&canvas, pixels, 100, 60, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, 100, 60}, 0));
    for (int y = 0; y < 60 * scale; ++y)
        for (int x = 0; x < 100 * scale; ++x)
            assert(pixels[y * stride + x] == (x < width * scale && y < height * scale ? 0x008000 : 0xffffff));
}
int main(void) {
    const char html[] =
        "<style>body{margin:0;background:white}.box{--w:40px;--h:20px;"
        "width:var(--w);height:var(--h);min-width:var(--mnw,10px);max-width:var(--mxw,100px);"
        "min-height:var(--mnh,5px);max-height:var(--mxh,80px);background:green}"
        ".wide{--w:80px;--h:30px}"
        "#bad{width:50px;width:var(--missing);height:22px;height:var(--missing);"
        "min-width:20px;min-width:var(--missing);max-width:30px;max-width:var(--missing);"
        "min-height:20px;min-height:var(--missing);max-height:30px;max-height:var(--missing)}"
        "#parent{width:120px;height:80px;min-width:10px;max-width:100px;min-height:5px;max-height:90px}"
        "#inherit{width:var(--no,inherit);height:var(--no,inherit);min-width:var(--no,inherit);"
        "max-width:var(--no,inherit);min-height:var(--no,inherit);max-height:var(--no,inherit)}"
        "#initial{width:var(--no,initial);height:var(--no,unset);min-width:var(--no,initial);"
        "max-width:var(--no,initial);min-height:var(--no,unset);max-height:var(--no,unset)}"
        "#percent{width:var(--a,50%);height:var(--b,25%)}"
        "#priority{width:var(--no,40px)!important;width:70px}"
        "#plainWins{width:var(--no,40px);width:70px}"
        "#invalidSyntax{width:60px;width:var(no)}"
        "#invalidValue{--v:red;width:70px;width:var(--v)}"
        "#zero{width:var(--v,0px);height:var(--v,0px)}"
        "#relative{width:var(--v,2em);height:var(--v,2em)}"
        "#directInherit{max-width:inherit}"
        "#directReset{max-width:20px;max-width:initial}"
        "</style><div id=card class=box></div><div id=bad></div>"
        "<div id=parent><div id=inherit></div><div id=percent></div><div id=directInherit></div></div>"
        "<div id=initial></div><div id=priority></div><div id=plainWins></div>"
        "<div id=invalidSyntax></div><div id=invalidValue></div><div id=zero></div><div id=relative></div>"
        "<div id=directReset></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    sizes(view, "card", 40, 20, 10, 100, 5, 80);
    sizes(view, "bad", 0, 0, 0, 0, 0, 0);
    sizes(view, "inherit", 120, 80, 10, 100, 5, 90);
    sizes(view, "initial", 0, 0, 0, 0, 0, 0);
    sizes(view, "percent", -50, -2501, 0, 0, 0, 0);
    sizes(view, "priority", 40, 0, 0, 0, 0, 0);
    sizes(view, "plainWins", 70, 0, 0, 0, 0, 0);
    sizes(view, "invalidSyntax", 60, 0, 0, 0, 0, 0);
    sizes(view, "invalidValue", 0, 0, 0, 0, 0, 0);
    sizes(view, "zero", INT_MIN, INT_MIN, 0, 0, 0, 0);
    sizes(view, "relative", 32, 32, 0, 0, 0, 0);
    sizes(view, "directInherit", 0, 0, 0, 100, 0, 0);
    sizes(view, "directReset", 0, 0, 0, 0, 0, 0);
    sb_view_destroy(view);
    const char page[] = "<style>body{margin:0;background:white}.box{--w:40px;--h:20px;"
                        "width:var(--w);height:var(--h);min-width:var(--min,10px);max-width:var(--max,100px);"
                        "min-height:var(--mh,5px);max-height:var(--xh,80px);background:green}"
                        ".wide{--w:80px;--h:30px}.bounded{--w:80px;--h:30px;--max:60px;--mh:36px}"
                        "</style><div id=card class=box></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 100));
    for (int scale = 1; scale <= 2; ++scale)
        paint(view, 40, 20, scale);
    size_t card = index_of(view, "card");
    assert(!sb_document_update(view, card, "box wide", NULL));
    for (int scale = 1; scale <= 2; ++scale)
        paint(view, 80, 30, scale);
    assert(!sb_document_update(view, card, "box bounded", NULL));
    for (int scale = 1; scale <= 2; ++scale)
        paint(view, 60, 36, scale);
    assert(!sb_document_update(view, card, "box", NULL));
    for (int scale = 1; scale <= 2; ++scale)
        paint(view, 40, 20, scale);
    sb_view_destroy(view);
    puts("custom property sizes passed");
}
