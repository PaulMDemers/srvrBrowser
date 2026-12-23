#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static const char html[] = "<style>body{margin:0;background:white}.outer{width:80px}"
    ".grid{display:grid;grid-template-columns:minmax(10px,20px) minmax(20px,30px);column-gap:2px;"
    "height:10px;margin-left:auto;margin-right:auto;background:#eeeeee}"
    ".grid{width:min-content}.grid.max{width:max-content}a{display:block}.a{background:#aa0000}.b{background:#0000aa}"
    "</style><div class=outer><div id=grid class=grid><a class=a href=a></a>"
    "<a class=b href=b></a></div></div>";
static const char script[] = "let g=document.querySelector('#grid');"
    "function wide(){return g.classList.toggle('max');}"
    "function restore(){return !g.classList.toggle('max',false);}";
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void check(sb_view *view, int wide, int zoom, int density) {
    int width = 100 * zoom, height = 30 * zoom;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    int stride = width * density + 3;
    size_t count = (size_t)stride * height * density;
    uint32_t *pixels = malloc(count * sizeof(*pixels)); assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int left = (wide ? 14 : 24) * zoom, right = (wide ? 66 : 56) * zoom;
    for (int y = 0; y < height * density; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / density, dy = y / density;
        uint32_t expected = 0xffffff; const char *target = NULL;
        if (x >= width * density) expected = 0xaaaaaaaa;
        else if (dx >= left && dx < right && dy < 10 * zoom) {
            expected = 0xeeeeee;
            if (dx < left + (wide ? 20 : 10) * zoom) { expected = 0xaa0000; target = "a"; }
            else if (dx >= left + (wide ? 22 : 12) * zoom && dx < left + (wide ? 52 : 32) * zoom) {
                expected = 0x0000aa; target = "b";
            }
        }
        assert(pixels[(size_t)y * stride + x] == expected);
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
    stage(realm, "wide"); check(view, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, 1);
    stage(realm, "restore"); check(view, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    return 0;
}
