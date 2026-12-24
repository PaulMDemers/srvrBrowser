#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Chrome preflight gridcap/frames: width 54, min-content contribution 30,
 * second contribution 16; stretched second-row links expose 30/24 tracks.
 * Fixed comparison uses 30/16, leaving the last 8px empty. */
static const char html[] =
    "<style>body{margin:0;background:white}.grid{display:grid;width:54px;"
    "grid-template-rows:10px 10px}.cap{grid-template-columns:minmax(min-content,30px) minmax(0px,60px)}"
    ".fixed{grid-template-columns:30px 16px}a{display:block}"
    ".first{grid-row:1;grid-column:1;width:30px}.second{grid-row:1;grid-column:2;width:16px}"
    ".left{grid-row:2;grid-column:1;background:#aa0000}"
    ".right{grid-row:2;grid-column:2;background:#0000aa}</style>"
    "<div id=g class='grid cap'><div class=first></div><div class=second></div>"
    "<a class=left href=left></a><a class=right href=right></a></div>";
static const char script[] =
    "let g=document.querySelector('#g');let list=g.classList;"
    "function fixed(){g.classList='grid fixed';return list.toString()==='grid fixed';}"
    "function capped(){g.classList='grid cap';return list.toString()==='grid cap';}";
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void check(sb_view *v, int fixed, int zoom, int density) {
    int width = 64 * zoom, height = 24 * zoom;
    assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, width));
    int stride = width * density + 3;
    size_t count = (size_t)stride * height * density;
    uint32_t *pixels = malloc(count * sizeof(*pixels)); assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    for (int y = 0; y < height * density; ++y)
        for (int x = 0; x < stride; ++x) {
            int dx = x / density / zoom, dy = y / density / zoom;
            uint32_t color = 0xffffff; const char *target = NULL;
            if (x >= width * density) color = 0xaaaaaaaa;
            else if (dy >= 10 && dy < 20) {
                if (dx < 30) { color = 0xaa0000; target = "left"; }
                else if (dx < (fixed ? 46 : 54)) { color = 0x0000aa; target = "right"; }
            }
            assert(pixels[(size_t)y * stride + x] == color);
            if (density == 1 && x < width) {
                size_t hit = sb_view_link_at(v, x, y);
                if (target) assert(hit && !strcmp(sb_view_link_href(v, hit), target));
                else assert(!hit);
            }
        }
    free(pixels);
}
static void all(sb_view *v, int fixed) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int density = 1; density <= 2; ++density) check(v, fixed, zoom, density);
}
int main(void) {
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 64));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all(v, 0);
    stage(realm, "fixed"); check(v, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(v, 1);
    stage(realm, "capped"); check(v, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(v, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(v);
    puts("min-content fixed-maximum columns pixels and hits passed"); return 0;
}
