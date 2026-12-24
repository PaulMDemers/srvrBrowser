#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char html[] =
    "<style>body{margin:0;background:white}.grid{display:grid;width:100px;height:10px;"
    "grid-template-rows:10px;justify-content:start;background:#eeeeee}"
    ".fraction{grid-template-columns:47.5px 24.5px}.control{grid-template-columns:47px 25px}"
    "a{display:block}.a{background:#aa0000}.b{background:#0000aa}</style>"
    "<div id=g class='grid fraction'><a class=a href=a></a><a class=b href=b></a></div>";
static const char script[] = "let g=document.querySelector('#g');"
                             "function control(){return g.classList.replace('fraction','control');}"
                             "function fraction(){return g.classList.replace('control','fraction');}";
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void check(sb_view *v, int control, int zoom, int density) {
    int width = 120 * zoom / 100, height = 20 * zoom / 100;
    assert(!sb_view_set_zoom(v, zoom) && !sb_view_layout(v, width));
    int stride = width * density + 3;
    size_t count = (size_t)stride * height * density;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i)
        pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    /* At 2x, the 47.5px track ends at physical x=95. Its logical
     * hit area remains 48px wide regardless of backing density. */
    int edge = ((control ? 94 : 95) * zoom * density + 100) / 200;
    int end = (72 * zoom + 50) / 100, grid = 100 * zoom / 100, bottom = 10 * zoom / 100;
    for (int y = 0; y < height * density; ++y)
        for (int x = 0; x < stride; ++x) {
            int dx = x / density, dy = y / density;
            uint32_t color = 0xffffff;
            const char *target = NULL;
            if (x >= width * density)
                color = 0xaaaaaaaa;
            else if (dx < grid && dy < bottom) {
                color = 0xeeeeee;
                if (x < edge) {
                    color = 0xaa0000;
                    target = "a";
                } else if (dx < end) {
                    color = 0x0000aa;
                    target = "b";
                }
            }
            assert(pixels[(size_t)y * stride + x] == color);
            if (density == 1 && x < width) {
                size_t hit = sb_view_link_at(v, x, y);
                if (target)
                    assert(hit && !strcmp(sb_view_link_href(v, hit), target));
                else
                    assert(!hit);
            }
        }
    free(pixels);
}
static void all(sb_view *v, int control) {
    const int zooms[] = {100, 150, 200};
    for (int i = 0; i < 3; ++i)
        for (int d = 1; d <= 2; ++d)
            check(v, control, zooms[i], d);
}
int main(void) {
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 120));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all(v, 0);
    stage(realm, "control");
    check(v, 0, 1 * 100, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all(v, 1);
    stage(realm, "fraction");
    check(v, 1, 100, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all(v, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
    puts("fractional grid track pixels and hits passed");
    return 0;
}
