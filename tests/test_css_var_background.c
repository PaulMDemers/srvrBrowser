#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t node_index(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id))
            return i;
    assert(!"missing node");
    return 0;
}
static void background(sb_view *view, const char *id, int present, uint32_t expected) {
    sb_style *s = &view->doc.nodes[node_index(view, id)].style;
    if (s->has_background != present || (present && s->background != expected))
        fprintf(stderr, "%s: got has=%d color=%06x, expected has=%d color=%06x\n", id, s->has_background,
                s->background, present, expected);
    assert(s->has_background == present && (!present || s->background == expected));
}
static void paint(sb_view *view, int scale, uint32_t expected) {
    uint32_t pixels[40 * 40] = {0};
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, 20, 20, 20 * scale, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, 20, 20}, 0));
    for (int y = 0; y < 20 * scale; ++y)
        for (int x = 0; x < 20 * scale; ++x)
            assert(pixels[y * 20 * scale + x] == expected);
}
int main(void) {
    const char html[] =
        "<style>body{--theme:red;color:blue;background:white}"
        ".theme{background-color:var(--theme)}#scope{--theme:green}"
        "#fallback{background-color:var(--missing,purple)}"
        "#invalid{background-color:red;background-color:var(--missing)}"
        "#bad{--tone:10px;background-color:red;background-color:var(--tone)}"
        "#current{--tone:currentColor;background-color:var(--tone)}"
        "#transparent{--tone:transparent;background-color:var(--tone)}"
        "#alpha{--tone:rgba(255,0,0,.5);background-color:var(--tone)}"
        "#before{background:green;background-color:var(--theme)}"
        "#after{background-color:var(--theme);background:green}"
        "#priority{background-color:var(--theme)!important;background:green}"
        "#reversePriority{background:green!important;background-color:var(--theme)}"
        "#image{background:linear-gradient(red,blue);background-color:var(--theme)}"
        "#parent{background-color:blue}#inherit{background-color:var(--missing,inherit)}"
        "#currentParent{--tone:currentColor;background-color:var(--tone);color:blue}"
        "#currentChild{background-color:inherit;color:red}"
        ".active{--theme:blue}</style>"
        "<div id=plain class=theme></div><div id=scope><div id=child class=theme></div></div>"
        "<div id=fallback></div><div id=invalid></div><div id=bad></div><div id=current></div>"
        "<div id=transparent></div><div id=before></div><div id=after></div>"
        "<div id=alpha></div><div id=priority></div><div id=reversePriority></div><div id=image></div>"
        "<div id=parent><div id=inherit></div></div>"
        "<div id=currentParent><div id=currentChild></div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 20));
    background(view, "plain", 1, 0xff0000);
    background(view, "child", 1, 0x008000);
    background(view, "fallback", 1, 0x800080);
    background(view, "invalid", 0, 0);
    background(view, "bad", 0, 0);
    background(view, "current", 1, 0x0000ff);
    background(view, "transparent", 0, 0);
    background(view, "before", 1, 0xff0000);
    background(view, "after", 1, 0x008000);
    background(view, "inherit", 1, 0x0000ff);
    background(view, "alpha", 1, 0xff0000);
    assert(view->doc.nodes[node_index(view, "alpha")].style.background_transparency == 127);
    background(view, "priority", 1, 0xff0000);
    background(view, "reversePriority", 1, 0x008000);
    background(view, "image", 1, 0xff0000);
    assert(view->doc.nodes[node_index(view, "image")].style.gradient.count == 2);
    background(view, "currentParent", 1, 0x0000ff);
    background(view, "currentChild", 1, 0xff0000);
    sb_view_destroy(view);
    const char painted[] = "<style>body{margin:0;background:white;--theme:red}"
                           ".theme{width:20px;height:20px;background-color:var(--theme)}"
                           ".active{--theme:blue}</style><div id=mutate class=theme></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, painted, strlen(painted)) && !sb_view_layout(view, 20));
    for (int scale = 1; scale <= 2; ++scale)
        paint(view, scale, 0xff0000);
    size_t index = node_index(view, "mutate");
    assert(!sb_document_update(view, index, "theme active", NULL));
    for (int scale = 1; scale <= 2; ++scale)
        paint(view, scale, 0x0000ff);
    assert(!sb_document_update(view, index, "theme", NULL));
    for (int scale = 1; scale <= 2; ++scale)
        paint(view, scale, 0xff0000);
    sb_view_destroy(view);
    const char alpha[] =
        "<style>body{margin:0;background:white;--theme:rgba(255,0,0,.5)}"
        ".theme{width:20px;height:20px;background-color:var(--theme)}</style><div class=theme></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, alpha, strlen(alpha)) && !sb_view_layout(view, 20));
    for (int scale = 1; scale <= 2; ++scale)
        paint(view, scale, 0xff7f7f);
    sb_view_destroy(view);
    puts("custom property background-color passed");
}
