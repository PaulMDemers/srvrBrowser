#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static const char html[] = "<style>body{margin:0;background:white}"
    ".grid{display:grid;width:64px;height:34px;grid-template-columns:repeat(3,20px);"
    "grid-template-rows:repeat(3,10px);gap:2px;background:#eeeeee}a{display:block}"
    ".a{grid-column:1 / 3;grid-row:1 / 2;background:#aa0000}"
    ".moved .a{grid-column:2 / 4;grid-row:1 / 3}"
    ".b{order:-1;grid-column:2 / 4;grid-row:2 / 4;background:#0000aa}"
    ".c{grid-column:1 / 2;grid-row:3 / 4;background:#008800}</style>"
    "<div id=grid class=grid><a class=a href=a></a><a class=b href=b></a>"
    "<a class=c href=c></a></div>";
static const char script[] =
    "let g=document.querySelector('#grid');"
    "function move(){g.classList.add('moved');return g.classList.contains('moved');}"
    "function restore(){g.classList.remove('moved');return !g.classList.contains('moved');}";
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
/* B has order -1, so A wins paint and hits where their spans overlap.
 * The expected frame is computed from independent rectangles. */
static void check(sb_view *view, int moved, int zoom, int density) {
    int width = 80 * zoom, height = 50 * zoom;
    assert(!sb_view_set_zoom(view, 100 * zoom) && !sb_view_layout(view, width));
    int stride = width * density + 3;
    size_t count = (size_t)stride * height * density;
    uint32_t *pixels = malloc(count * sizeof(*pixels)); assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    for (int y = 0; y < height * density; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / density, dy = y / density;
        uint32_t expected = 0xffffff; const char *target = NULL;
        if (x >= width * density) expected = 0xaaaaaaaa;
        else if (dx < 64 * zoom && dy < 34 * zoom) {
            expected = 0xeeeeee;
            if (dx >= 22 * zoom && dx < 64 * zoom && dy >= 12 * zoom && dy < 34 * zoom) {
                expected = 0x0000aa; target = "b";
            }
            if (dx >= (moved ? 22 : 0) * zoom && dx < (moved ? 64 : 42) * zoom &&
                dy < (moved ? 22 : 10) * zoom) { expected = 0xaa0000; target = "a"; }
            if (dx < 20 * zoom && dy >= 24 * zoom && dy < 34 * zoom) {
                expected = 0x008800; target = "c";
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
static void all(sb_view *view, int moved) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int density = 1; density <= 2; ++density) check(view, moved, zoom, density);
}
int main(void) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all(view, 0);
    stage(realm, "move"); check(view, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, 1);
    stage(realm, "restore"); check(view, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    return 0;
}
