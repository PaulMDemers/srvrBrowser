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

static void display(sb_view *view, const char *id, sb_display expected, int grid, int flex) {
    const sb_style *style = &view->doc.nodes[index_of(view, id)].style;
    if (style->display != expected || style->grid != grid || style->flex_row != flex)
        fprintf(stderr, "%s: display=%d grid=%d flex=%d expected=%d/%d/%d\n", id, style->display, style->grid,
                style->flex_row, expected, grid, flex);
    assert(style->display == expected);
    assert(style->grid == grid && style->flex_row == flex);
}

static void check_frame(sb_view *view, int mode, int zoom, int density) {
    int factor = zoom / 100;
    int width = 80 * factor, height = 40 * factor, stride = width * density;
    assert(!sb_view_set_zoom(view, zoom));
    assert(!sb_view_layout(view, width));
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int bx = mode == 0 ? 30 : 0;
    int by = mode == 0 ? 0 : mode == 1 ? 20 : 10;
    for (int y = 0; y < height * density; ++y) {
        for (int x = 0; x < width * density; ++x) {
            int px = x / (factor * density), py = y / (factor * density);
            int a = mode != 3 && px < 20 && py < 10;
            int b = mode != 3 && px >= bx && px < bx + 20 && py >= by && py < by + 10;
            assert(pixels[(size_t)y * stride + x] == (a || b ? 0x008000 : 0xffffff));
            if (density == 1) {
                size_t hit = sb_view_link_at(view, x, y);
                if (a || b)
                    assert(hit && !strcmp(sb_view_link_href(view, hit), a ? "#a" : "#b"));
                else
                    assert(!hit);
            }
        }
    }
    free(pixels);
}

static void paired(void) {
    const char page[] =
        "<style>body{--outside:InLiNe;--inside:grid}"
        "#a{display:inline flex}#b{display:grid inline}#c{display:flow-root inline}"
        "#d{display:block flex}#e{display:GRID/**/block}#f{display:block flow-root}"
        "#g{display:flow inline}#h{display:flow}#i{display:var(--outside) var(--inside)}"
        "#j{display:block;display:initial}#k{display:flex;display:unset}"
        "#l{display:block grid}#m{display:inherit}"
        "#n{display:flex;display:inline block;display:grid flex;display:inline inline;"
        "display:inline-block flow;display:block flex grid;display:flex,inline;display:none grid}"
        "#o{display:grid;display:var(--outside) var(--outside)}"
        "</style><div id=a></div><div id=b></div><div id=c></div><div id=d></div>"
        "<div id=e></div><div id=f></div><div id=g></div><span id=h></span>"
        "<div id=i></div><div id=j></div><div id=k></div><div id=l><div id=m></div></div>"
        "<div id=n></div><div id=o></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view,page,strlen(page)) && !sb_view_layout(view,80));
    display(view,"a",SB_INLINE_BLOCK,0,1);
    display(view,"b",SB_INLINE_BLOCK,1,0);
    display(view,"c",SB_INLINE_BLOCK,0,0);
    display(view,"d",SB_BLOCK,0,1);
    display(view,"e",SB_BLOCK,1,0);
    display(view,"f",SB_BLOCK,0,0);
    assert(view->doc.nodes[index_of(view,"f")].style.flow_root);
    display(view,"g",SB_INLINE,0,0);
    display(view,"h",SB_BLOCK,0,0);
    display(view,"i",SB_INLINE_BLOCK,1,0);
    display(view,"j",SB_INLINE,0,0);
    display(view,"k",SB_INLINE,0,0);
    display(view,"m",SB_BLOCK,1,0);
    display(view,"n",SB_BLOCK,0,1);
    display(view,"o",SB_INLINE,0,0);
    sb_view_destroy(view);
}

int main(void) {
    paired();
    const char html[] =
        "<style>body{--d:grid}#invalid{display:block;display:var(--missing)}"
        "#initial{display:block;display:var(--missing,initial)}"
        "#unset{display:block;display:var(--missing,unset)}"
        "#bad{--v:red;display:block;display:var(--v)}"
        "#malformed{display:block;display:var(nope)}"
        "#priority{display:var(--d)!important;display:block}"
        "#literalAfter{display:var(--d);display:block}"
        "#parent{display:flex}#inherit{display:var(--missing,inherit)}"
        "#parentGrid{display:grid}#inheritGrid{display:var(--missing,inherit)}"
        "</style><div id=invalid></div><div id=initial></div><div id=bad></div>"
        "<div id=malformed></div><div id=priority></div><div id=unset></div><div id=literalAfter></div>"
        "<div id=parent><div id=inherit></div></div><div id=parentGrid><div id=inheritGrid></div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    display(view, "invalid", SB_INLINE, 0, 0);
    display(view, "initial", SB_INLINE, 0, 0);
    display(view, "unset", SB_INLINE, 0, 0);
    display(view, "bad", SB_INLINE, 0, 0);
    display(view, "malformed", SB_BLOCK, 0, 0);
    display(view, "priority", SB_BLOCK, 1, 0);
    display(view, "literalAfter", SB_BLOCK, 0, 0);
    display(view, "inherit", SB_BLOCK, 0, 1);
    display(view, "inheritGrid", SB_BLOCK, 1, 0);
    sb_view_destroy(view);

    const char page[] =
        "<style>body{margin:0;background:white}.box{--d:grid;display:var(--d);"
        "grid-template-columns:20px 20px;column-gap:10px;row-gap:10px;flex-direction:column;width:60px}"
        ".flex{--d:flex}.block{--d:block}.none{--d:none}"
        ".box a{display:block;width:20px;height:10px;background:green}</style>"
        "<div id=box class=box><a href='#a'></a><a href='#b'></a></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 80));
    size_t box = index_of(view, "box");
    const char *classes[] = {"box", "box flex", "box block", "box none", "box"};
    for (int step = 0; step < 5; ++step) {
        if (step)
            assert(!sb_document_update(view, box, classes[step], NULL));
        int mode = step == 4 ? 0 : step;
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density)
                check_frame(view, mode, zoom, density);
    }
    sb_view_destroy(view);
    puts("custom property display passed");
}
