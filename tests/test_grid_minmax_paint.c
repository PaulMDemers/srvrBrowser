#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char html[] = "<style>body{margin:0;background:white}"
    ".grid{display:grid;width:100px;height:100px;overflow:hidden;gap:4px;background:#eeeeee;"
    "grid-template-columns:minmax(60px,1fr) minmax(20px,1fr) 1fr;"
    "grid-template-rows:minmax(60%,1fr) minmax(20px,1fr) 1fr}"
    ".grid.zero{grid-template-columns:minmax(60px,1fr) minmax(20px,1fr) minmax(0px,1fr);grid-template-rows:minmax(60%,1fr) minmax(20px,1fr) minmax(0px,1fr)}"
    ".grid.wide{width:120px;height:120px}a{display:block}.lastcol{width:40px}.lastrow{height:30px}"
    ".inner{display:block;width:20px;height:10px;background:#ffff00}"
    ".a{background:#aa0000}.b{background:#0000aa}.c{background:#008800}"
    ".d{background:#aa5500}.e{background:#660099}.f{background:#007777}"
    ".g{background:#777700}.h{background:#555555}.i{background:#aa0077}</style>"
    "<div id=grid class=grid><a class=a href=a><span class=inner></span></a>"
    "<a class=b href=b></a><a class='c lastcol' href=c></a><a class=d href=d></a>"
    "<a class=e href=e></a><a class='f lastcol' href=f></a><a class='g lastrow' href=g></a>"
    "<a class='h lastrow' href=h></a><a class='i lastrow lastcol' href=i></a></div>";
static const char script[] = "function widen(){let n=document.querySelector('#grid');"
    "n.className='grid wide';return n.className==='grid wide';}"
    "function restore(){let n=document.querySelector('#grid');n.className='grid';"
    "return n.className==='grid';}"
    "function zero(){document.querySelector('#grid').className='grid zero';return true;}"
    "function zeroWide(){document.querySelector('#grid').className='grid zero wide';return true;}";
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
/* The automatic last tracks are at least 40px wide and 30px tall.
 * With explicit zero floors, 100px gives 60/20/12 on each axis; at 120px
 * columns become 60/26/26 and rows 72/20/20. Oversized links in the last
 * tracks are clipped to the grid; the yellow descendant stays linked. */
static void check(sb_view *view, int wide, int zero, int zoom, int scale) {
    int width = 140*zoom, height = 140*zoom, box = (wide ? 120 : 100)*zoom;
    assert(!sb_view_set_zoom(view, zoom*100) && !sb_view_layout(view, width));
    int stride = width*scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels)); assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
    const int x0[] = {0,64,wide && zero ? 94 : 88}, x1[] = {60,wide && zero ? 90 : 84,wide ? 120 : 100};
    const int y0[] = {0,wide ? 76 : 64,wide ? 100 : 88};
    const int y1[] = {wide ? 72 : 60,wide ? 96 : 84,wide ? 120 : 100};
    const uint32_t colors[] = {0xaa0000,0x0000aa,0x008800,0xaa5500,0x660099,
                               0x007777,0x777700,0x555555,0xaa0077};
    const char *href[] = {"a","b","c","d","e","f","g","h","i"};
    for (int y = 0; y < height*scale; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x/scale/zoom, dy = y/scale/zoom;
        uint32_t color = 0xffffff; const char *target = NULL;
        if (x >= width*scale) color = 0xaaaaaaaa;
        else if (x/scale < box && y/scale < box) {
            color = 0xeeeeee;
            for (int row = 0; row < 3; ++row) for (int col = 0; col < 3; ++col) {
                int i = row*3+col;
                if (dx >= x0[col] && dx < x1[col] && dy >= y0[row] && dy < y1[row]) {
                    color = colors[i]; target = href[i];
                }
            }
            if (dx < 20 && dy < 10) { color = 0xffff00; target = "a"; }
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
static void all_scales(sb_view *view, int wide, int zero) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, wide, zero, zoom, scale);
}
int main(void) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 140));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all_scales(view, 0, 0);
    stage(realm, "widen"); check(view, 0, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, 1, 0);
    stage(realm, "restore"); check(view, 1, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, 0, 0);
    stage(realm, "zero"); check(view, 0, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, 0, 1);
    stage(realm, "zeroWide"); check(view, 0, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, 1, 1);
    stage(realm, "restore"); check(view, 1, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, 0, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    puts("grid minmax pixels and hits passed"); return 0;
}
