#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t named(const sb_view *view, const char *id) {
    for (size_t i = 1; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing element");
    return 0;
}

/* Compare the initial rendering to a stack of 6px bands. Dialog UA
 * positioning and summary markers are reset to isolate disclosure. */
static void frame(sb_view *view, int zoom, int density, int reveal) {
    int width = 40 * zoom, height = 72 * zoom, stride = width * density;
    uint32_t pixels[160 * 288];
    struct desk_canvas canvas;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, canvas.clip, 0));
    assert(!strstr(sb_view_text(view), "ignore"));
    size_t links[] = {named(view, "inside"), named(view, "live"), named(view, "author")};
    for (int y = 0; y < height * density; ++y) {
        int row = y / (6 * zoom * density);
        int which = row == 2 ? 0 : row == 4 ? 1 : reveal && row == 5 ? 2 : -1;
        uint32_t color = which >= 0 ? 0x0000ff : row < 5 ? 0x008000 :
                         row < 9 + reveal ? 0xff0000 : 0xffffff;
        for (int x = 0; x < stride; ++x) {
            assert(pixels[y * stride + x] == color);
            if (density == 1)
                assert(sb_view_link_at(view, x, y) == (which < 0 ? 0 : links[which]));
        }
    }
    assert(!sb_view_focus(view, 0));
    for (int i = 0; i < 2 + reveal; ++i)
        assert(sb_view_focus_next(view, 0) == links[i]);
    assert(sb_view_focus_next(view, 0) == links[0]);
}

int main(void) {
    const char html[] =
        "<!doctype html><style>body{margin:0;background:white}"
        "summary{list-style:none;height:6px;background:green}"
        "dialog{position:static;padding:0;border:none;margin:0;width:auto;height:auto}"
        "a{display:block;height:6px;background:blue}.reveal dialog{display:block}"
        "address,search,legend,hgroup{height:6px;background:red}</style>"
        "<details id=closed>ignore<a href=bad></a><summary id=first></summary>"
        "<summary></summary>ignore</details>"
        "<details open=false><summary></summary><a id=inside href=ok></a>"
        "<details><summary></summary><a href=bad></a></details></details>"
        "<dialog><a href=bad></a></dialog><dialog OPEN><a id=live href=ok></a></dialog>"
        "<div id=toggle><dialog><a id=author href=ok></a></dialog></div>"
        "<datalist><a href=bad></a></datalist>"
        "<address></address><search></search><legend></legend><hgroup></hgroup>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 40));
    assert(view->doc.nodes[named(view, "closed")].style.display == SB_BLOCK);
    assert(view->doc.nodes[named(view, "first")].style.display == SB_BLOCK);
    for (int pass = 0; pass < 3; ++pass) {
        if (pass) assert(!sb_document_update(view, named(view, "toggle"), pass == 1 ? "reveal" : "", NULL));
        for (int zoom = 1; zoom <= 2; ++zoom)
            for (int density = 1; density <= 2; ++density) frame(view, zoom, density, pass == 1);
    }
    const char nested[] =
        "<details><div><summary>nested</summary></div><summary hidden>first</summary>"
        "<summary>second</summary>body</details>"
        "<details open hidden><summary>secret</summary></details>"
        "<details open><summary>shown</summary><div>visible</div></details>"
        "<datalist style='display:block'>author</datalist>";
    assert(!sb_view_load_html(view, nested, strlen(nested)) && !sb_view_layout(view, 120));
    const char *text = sb_view_text(view);
    assert(!strstr(text, "nested") && !strstr(text, "first") && !strstr(text, "second"));
    assert(!strstr(text, "body") && !strstr(text, "secret"));
    assert(strstr(text, "shown") && strstr(text, "visible") && strstr(text, "author"));
    sb_view_destroy(view);
    puts("initial details, dialog, datalist and flow display passed");
    return 0;
}
