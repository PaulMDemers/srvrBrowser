#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char html[] =
    "<style>body{margin:0;background:white}.grid{display:grid;width:10px;height:100px;"
    "grid-template-columns:10px;row-gap:10px;align-content:start;background:#eeeeee}"
    ".auto{grid-template-rows:auto auto}.fixed{grid-template-rows:40px 50px}"
    "a{display:block}.a{background:#aa0000}.b{background:#0000aa}</style>"
    "<div id=g class='grid auto'><a class=a href=a><span style='display:block;height:10px'></span></a>"
    "<a class=b href=b><span style='display:block;height:20px'></span></a></div>";
static const char script[] = "let g=document.querySelector('#g');"
                             "function fixed(){return g.classList.replace('auto','fixed');}"
                             "function automatic(){return g.classList.replace('fixed','auto');}";
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void check(sb_view *v, int fixed, int zoom, int density) {
    int width = 20 * zoom, height = 120 * zoom;
    assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, width));
    int stride = width * density + 3;
    size_t count = (size_t)stride * height * density;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i)
        pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    for (int y = 0; y < height * density; ++y)
        for (int x = 0; x < stride; ++x) {
            int dx = x / density / zoom, dy = y / density / zoom;
            uint32_t color = 0xffffff;
            const char *target = NULL;
            if (x >= width * density)
                color = 0xaaaaaaaa;
            else if (dx < 10 && dy < 100) {
                color = 0xeeeeee;
                if (dy < (fixed ? 40 : 10)) {
                    color = 0xaa0000;
                    target = "a";
                } else if (dy >= (fixed ? 50 : 20) && dy < (fixed ? 100 : 40)) {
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
static void all(sb_view *v, int fixed) {
    for (int z = 1; z <= 2; ++z)
        for (int d = 1; d <= 2; ++d)
            check(v, fixed, z, d);
}
int main(void) {
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 20));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all(v, 0);
    stage(realm, "fixed");
    check(v, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all(v, 1);
    stage(realm, "automatic");
    check(v, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all(v, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
    puts("explicit auto rows pixels and hits passed");
    return 0;
}
