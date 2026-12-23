#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char html[] = "<style>body{margin:0;background:white}"
    ".grid{display:grid;width:50px;height:50px;gap:4px;place-content:start;"
    "grid-template-columns:minmax(10px,20px) minmax(10px,40px);"
    "grid-template-rows:minmax(10px,20px) minmax(10px,40px);background:#eeeeee}"
    ".grid.wide{width:80px;height:80px}a{display:block}"
    ".a{background:#aa0000}.b{background:#0000aa}.c{background:#008800}"
    ".d{background:#aa5500}</style>"
    "<div id=grid class=grid><a class=a href=a></a><a class=b href=b></a>"
    "<a class=c href=c></a><a class=d href=d></a></div>";
static const char script[] = "let g=document.querySelector('#grid');"
    "function widen(){g.classList.add('wide');return g.classList.contains('wide');}"
    "function restore(){g.classList.remove('wide');return !g.classList.contains('wide');}";
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
/* The first track reaches its 20px limit; the second grows from 26px to 40px. */
static void check(sb_view *view, int wide, int zoom, int density) {
    int width = 100 * zoom, height = 100 * zoom, box = (wide ? 80 : 50) * zoom;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    int stride = width * density + 3;
    size_t count = (size_t)stride * height * density;
    uint32_t *pixels = malloc(count * sizeof(*pixels)); assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
    const uint32_t colors[] = {0xaa0000,0x0000aa,0x008800,0xaa5500};
    const char *href[] = {"a","b","c","d"};
    for (int y = 0; y < height * density; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / density, dy = y / density;
        uint32_t color = 0xffffff; const char *target = NULL;
        if (x >= width * density) color = 0xaaaaaaaa;
        else if (dx < box && dy < box) {
            color = 0xeeeeee;
            int col = dx < 20 * zoom ? 0 : (dx >= 24 * zoom && dx < (wide ? 64 : 50) * zoom ? 1 : -1);
            int row = dy < 20 * zoom ? 0 : (dy >= 24 * zoom && dy < (wide ? 64 : 50) * zoom ? 1 : -1);
            if (row >= 0 && col >= 0) { int i = row * 2 + col; color = colors[i]; target = href[i]; }
        }
        assert(pixels[(size_t)y * stride + x] == color);
        if (density == 1 && x < width) {
            size_t hit = sb_view_link_at(view, x, y);
            if (target) assert(hit && !strcmp(sb_view_link_href(view, hit), target));
            else assert(!hit);
        }
    }
    free(pixels);
}
static void all(sb_view *view, int wide) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int density = 1; density <= 2; ++density) check(view, wide, zoom, density);
}
int main(void) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all(view, 0);
    stage(realm, "widen"); check(view, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, 1);
    stage(realm, "restore"); check(view, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    puts("grid fixed minmax pixels and hits passed"); return 0;
}
