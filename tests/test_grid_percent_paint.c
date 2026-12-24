#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char html[] = "<style>body{margin:0;background:white}"
    ".grid{display:grid;width:103px;height:83px;grid-template-columns:repeat(2,25%) 50%;"
    "grid-template-rows:repeat(2,50%);gap:4px;align-content:start;overflow:hidden;background:#eeeeee}"
    ".grid.wide{width:104px;height:84px}a{display:block}"
    ".a{background:#aa0000}.b{background:#0000aa}.c{background:#008800}"
    ".d{background:#aa5500}.e{background:#660099}.f{background:#007777}</style>"
    "<div id=grid class=grid><a class=a href=a></a><a class=b href=b></a><a class=c href=c></a>"
    "<a class=d href=d></a><a class=e href=e></a><a class=f href=f></a></div>";
static const char script[] = "function widen(){let n=document.querySelector('#grid');"
    "n.className='grid wide';return n.className==='grid wide';}"
    "function restore(){let n=document.querySelector('#grid');n.className='grid';"
    "return n.className==='grid';}";
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
/* Percent tracks resolve against content size before gaps. Snap each edge
 * independently; overflow is clipped at the grid's content box. */
static void check(sb_view *view, int wide, int zoom, int scale) {
    int width = 120*zoom, height = 100*zoom, w = (wide ? 104 : 103)*zoom;
    int h = (wide ? 84 : 83)*zoom, gap = 4*zoom;
    assert(!sb_view_set_zoom(view, zoom*100) && !sb_view_layout(view, width));
    int stride = width*scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels)); assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
    /* Derive each physical edge before rounding, including partial tracks. */
    w *= scale; h *= scale; gap *= scale;
    int x0[] = {0, (w + 4*gap + 2)/4, (w + 4*gap + 1)/2};
    int x1[] = {(w+2)/4, (w + 2*gap + 1)/2, w};
    int y0[] = {0, (h + 2*gap + 1)/2}, y1[] = {(h+1)/2, h};
    const uint32_t colors[] = {0xaa0000,0x0000aa,0x008800,0xaa5500,0x660099,0x007777};
    const char *href[] = {"a","b","c","d","e","f"};
    for (int y = 0; y < height*scale; ++y) for (int x = 0; x < stride; ++x) {
        uint32_t color = 0xffffff; const char *target = NULL;
        if (x >= width*scale) color = 0xaaaaaaaa;
        else if (x < w && y < h) {
            color = 0xeeeeee;
            for (int row = 0; row < 2; ++row) for (int col = 0; col < 3; ++col) {
                int i = row*3+col;
                if (x >= x0[col] && x < x1[col] && y >= y0[row] && y < y1[row]) {
                    color = colors[i]; target = href[i];
                }
            }
        }
        assert(pixels[(size_t)y*stride+x] == color);
        if (scale == 1 && x < width) {
            size_t hit = sb_view_link_at(view, x, y);
            if (target) assert(hit && !strcmp(sb_view_link_href(view, hit), target));
            else assert(!hit);
        }
    }
    free(pixels);
}
static void all_scales(sb_view *view, int wide) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, wide, zoom, scale);
}
int main(void) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 120));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all_scales(view, 0);
    stage(realm, "widen"); check(view, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, 1);
    stage(realm, "restore"); check(view, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    puts("percentage grid track pixels passed"); return 0;
}
