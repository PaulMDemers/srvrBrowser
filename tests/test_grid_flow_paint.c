#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static const char html[] = "<style>body{margin:0;background:white}"
    ".grid{display:grid;width:64px;height:22px;grid-template-columns:20px 20px 20px;"
    "grid-template-rows:10px 10px;gap:2px;overflow:hidden;background:#eeeeee}"
    ".grid.column{grid-auto-flow:column}"
    ".grid.pattern{grid:10px 10px / auto-flow 15px 20%;justify-content:start}a{display:block}"
    ".a{background:#aa0000}.b{background:#0000aa}.c{background:#008800}"
    ".d{background:#aa5500}.e{background:#660099}.f{background:#007777}</style>"
    "<div id=grid class=grid><a class=a href=a></a><a class=b href=b></a>"
    "<a class=c href=c></a><a class=d href=d></a><a class=e href=e></a>"
    "<a class=f href=f></a></div>";
static const char script[] =
    "let grid=document.querySelector('#grid');"
    "function column(){grid.classList.add('column');return grid.classList.contains('column');}"
    "function row(){grid.classList.remove('column');return !grid.classList.contains('column');}"
    "function pattern(){grid.classList.add('pattern');return grid.classList.contains('pattern');}"
    "function reset(){grid.classList.remove('pattern');return !grid.classList.contains('pattern');}";
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
/* Independent full-frame and per-pixel link assertions include the gaps. */
static void check(sb_view *view, int mode, int zoom, int density) {
    int width = 80 * zoom, height = 35 * zoom;
    assert(!sb_view_set_zoom(view, 100 * zoom) && !sb_view_layout(view, width));
    int stride = width * density + 3;
    size_t count = (size_t)stride * height * density;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    const uint32_t colors[] = {0xaa0000, 0x0000aa, 0x008800, 0xaa5500, 0x660099, 0x007777};
    const char *href[] = {"a", "b", "c", "d", "e", "f"};
    for (int y = 0; y < height * density; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / density, dy = y / density;
        uint32_t expected = 0xffffff;
        const char *target = NULL;
        if (x >= width * density) expected = 0xaaaaaaaa;
        else if (dx < 64 * zoom && dy < 22 * zoom) {
            expected = 0xeeeeee;
            for (int i = 0; i < 6; ++i) {
                int col = mode ? i / 2 : i % 3;
                int row = mode ? i % 2 : i / 3;
                /* The implicit 20% column is 12.8 CSS px wide. */
                int unit = zoom * density;
                int middle = (64 * unit + 2) / 5;
                const int pattern_left[] = {0, 17 * unit, 19 * unit + middle};
                int left = mode == 2 ? pattern_left[col] : col * 22 * unit;
                int item_width = mode == 2 ? (col == 1 ? middle : 15 * unit) : 20 * unit;
                int top = row * 12 * unit;
                if (x >= left && x < left + item_width && y >= top && y < top + 10 * unit) {
                    expected = colors[i]; target = href[i];
                }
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
static void all(sb_view *view, int column) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int density = 1; density <= 2; ++density) check(view, column, zoom, density);
}
int main(void) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all(view, 0);
    stage(realm, "column"); check(view, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, 1);
    stage(realm, "row"); check(view, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, 0);
    stage(realm, "pattern"); check(view, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, 2);
    stage(realm, "reset"); check(view, 2, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    return 0;
}
