#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t index_of(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}

static void same(sb_view *view, const char *actual_id, const char *expected_id) {
    const sb_style *a = &view->doc.nodes[index_of(view, actual_id)].style;
    const sb_style *b = &view->doc.nodes[index_of(view, expected_id)].style;
    if (a->flex != b->flex || a->flex_shrink != b->flex_shrink || a->flex_basis != b->flex_basis)
        fprintf(stderr, "%s flex differs from %s: %d/%d/%d vs %d/%d/%d\n", actual_id, expected_id,
                a->flex, a->flex_shrink, a->flex_basis, b->flex, b->flex_shrink, b->flex_basis);
    assert(a->flex == b->flex && a->flex_shrink == b->flex_shrink && a->flex_basis == b->flex_basis);
}

static void frame(sb_view *view, int wide, int zoom, int density) {
    int z = zoom / 100, width = 100 * z, height = 20 * z, stride = width * density;
    assert(!sb_view_set_zoom(view, zoom));
    assert(!sb_view_layout(view, width));
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int first_width = wide ? 75 : 50;
    for (int y = 0; y < height * density; ++y) {
        for (int x = 0; x < width * density; ++x) {
            int px = x / (z * density), py = y / (z * density);
            uint32_t expected = py >= 10 ? 0xffffff : px < first_width ? 0xff0000 : 0x0000ff;
            assert(pixels[(size_t)y * stride + x] == expected);
            if (density == 1) {
                size_t hit = sb_view_link_at(view, x, y);
                if (py < 10) assert(hit && !strcmp(sb_view_link_href(view, hit), px < first_width ? "one" : "two"));
                else assert(!hit);
            }
        }
    }
    free(pixels);
}

int main(void) {
    const char html[] = "<style>body{--f:2 .5 20px;--g:2;--s:.5;--b:20px}"
        "#reference{flex:2 .5 20px}#empty{flex:initial}"
        "#long{flex-grow:var(--g);flex-shrink:var(--s);flex-basis:var(--b)}"
        "#varAfter{flex:1 1 10px;flex:var(--f)}#normalAfter{flex:var(--f);flex:2 .5 20px}"
        "#priority{flex:var(--f)!important;flex-grow:7}"
        "#partial{flex-grow:2!important;flex:var(--f)}"
        "#fixedImportant{flex:2 .5 20px!important;flex:var(--missing)}"
        "#lateLong{flex:var(--f);flex-basis:20px;flex-shrink:.5;flex-grow:2}"
        "#noneRef{flex:none}#noneVar{flex:var(--missing,none)}"
        "#autoRef{flex:auto}#autoVar{flex:var(--missing,auto)}"
        "#zeroRef{flex:0}#zeroVar{flex:var(--missing,0)}"
        "#invalid{flex:2 .5 20px;flex:var(--missing)}"
        "#bad{--x:red;flex-grow:2;flex-grow:var(--x);flex-shrink:.5;flex-shrink:var(--x);flex-basis:20px;flex-basis:var(--x)}"
        "#malformed{flex:2 .5 20px;flex:var(nope)}#fallback{flex:var(--missing,2 .5 20px)}"
        "#split{flex:var(--g) var(--s) var(--b)}#parent{flex:2 .5 20px}#inherit{flex:var(--missing,inherit)}"
        "</style><div id=reference></div><div id=empty></div><div id=long></div><div id=varAfter></div>"
        "<div id=normalAfter></div><div id=priority></div><div id=partial></div><div id=fixedImportant></div><div id=lateLong></div>"
        "<div id=noneRef></div><div id=noneVar></div><div id=autoRef></div><div id=autoVar></div><div id=zeroRef></div><div id=zeroVar></div><div id=invalid></div>"
        "<div id=bad></div><div id=malformed></div><div id=fallback></div><div id=split></div>"
        "<div id=parent><div id=inherit></div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    same(view, "long", "reference");
    same(view, "varAfter", "reference");
    same(view, "normalAfter", "reference");
    same(view, "priority", "reference");
    same(view, "partial", "reference");
    same(view, "fixedImportant", "reference");
    same(view, "lateLong", "reference");
    same(view, "noneVar", "noneRef");
    same(view, "autoVar", "autoRef");
    same(view, "zeroVar", "zeroRef");
    same(view, "invalid", "empty");
    same(view, "bad", "empty");
    same(view, "malformed", "reference");
    same(view, "fallback", "reference");
    same(view, "split", "reference");
    same(view, "inherit", "reference");
    sb_view_destroy(view);

    const char page[] = "<style>body{margin:0;background:white}.parent{display:flex;width:100px;height:10px;"
        "--left:1 1 0px}.wide{--left:3 1 0px}.one{flex:var(--left);background:red}"
        ".two{flex:1 1 0px;background:blue}a{display:block}</style>"
        "<div id=parent class=parent><a class=one href=one></a><a class=two href=two></a></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 100));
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
    puts("custom property flex sizing passed");
}
