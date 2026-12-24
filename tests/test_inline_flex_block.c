#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t named(const sb_view *v, const char *id) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"element not found");
    return 0;
}

/* A block inside a flex item stays in the item's formatting context.
 * It must not split the surrounding inline sequence into three rows. */
static void sample(sb_view *v, int z, int d) {
    int w = 90*z, h = 30*z;
    uint32_t pixels[360*120];
    struct desk_canvas canvas;
    assert(!sb_view_set_zoom(v, 100*z) && !sb_view_layout(v, w));
    assert(v->doc.nodes[named(v, "outer")].style.display == SB_INLINE_BLOCK);
    assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, w*d, d));
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, w, h}, 0));
    size_t link = named(v, "link");
    for (int y = 0; y < h*d; ++y)
        for (int x = 0; x < w*d; ++x) {
            int px = x/d/z, py = y/d/z;
            int inside = px >= 10 && px < 40 && py < 10;
            uint32_t expected = py >= 20 || px >= 80 ? 0xffffff :
                px < 10 || px >= 70 ? 0xff0000 : inside ? 0x0000ff : 0x008000;
            assert(pixels[y*w*d + x] == expected);
            if (d == 1) assert(sb_view_link_at(v, x, y) == (inside ? link : 0));
        }
}

int main(void) {
    const char page[] = "<!doctype html><style>body{margin:0;line-height:0;background:white}"
        "i,#outer{display:inline-block;width:10px;height:20px;vertical-align:top;background:red}"
        "#outer{display:inline-flex;width:60px;background:green}"
        ".col{flex-direction:column}.item{width:60px;height:20px}"
        "a{display:block;width:50%;height:10px;background:blue}"
        ".position{position:relative}.layer{z-index:1}.float{float:left}</style>"
        "<i></i><div id=outer><div class=item><a id=link href=next></a></div></div><i></i>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 90));
    size_t root = named(v, "outer"), link = named(v, "link");
    for (int direction = 0; direction < 2; ++direction) {
        assert(!sb_document_update(v, root, direction ? "col" : "", NULL));
        for (int z = 1; z <= 2; ++z)
            for (int d = 1; d <= 2; ++d) sample(v, z, d);
    }
    const char *fallback[] = {"position", "layer", "float"};
    for (size_t i = 0; i < sizeof fallback / sizeof *fallback; ++i) {
        assert(!sb_document_update(v, link, fallback[i], NULL));
        assert(v->doc.nodes[root].style.display == SB_BLOCK);
        assert(!sb_document_update(v, link, "", NULL));
        sample(v, 1, 1);
    }
    sb_view_destroy(v);
    puts("inline flex nested block and link geometry passed");
    return 0;
}
