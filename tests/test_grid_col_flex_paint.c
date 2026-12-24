#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char html[] =
    "<style>body{margin:0;background:white}.grid{display:grid;width:400px;"
    "grid-template-rows:10px}.flex{grid-template-columns:40px minmax(min-content,1fr) auto minmax(20px,2fr)}"
    ".fixed{grid-template-columns:40px 100px 180px 80px}a{display:block}"
    ".a{background:#aa0000}.b{background:#0000aa}.c{background:#008800}.d{background:#aa5500}</style>"
    "<div id=g class='grid flex'><a class=a href=a></a><a class=b href=b><span "
    "style='display:block;width:100px'></span></a>"
    "<a class=c href=c><span style='display:block;width:200px'></span></a><a class=d href=d></a></div>";
static const char script[] =
    "let g=document.querySelector('#g');let list=g.classList;"
    "function fixed(){g.classList='grid fixed';return list.toString()==='grid fixed';}"
    "function flexible(){g.classList='grid flex';return list.toString()==='grid flex';}";
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void check(sb_view *v, int fixed, int zoom, int density) {
    int width = 420 * zoom, height = 20 * zoom;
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
            else if (dx < 400 && dy < 10) {
                if (dx < 40) {
                    color = 0xaa0000;
                    target = "a";
                } else if (dx < 140) {
                    color = 0x0000aa;
                    target = "b";
                } else if (dx < (fixed ? 320 : 340)) {
                    color = 0x008800;
                    target = "c";
                } else {
                    color = 0xaa5500;
                    target = "d";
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
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 420));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all(v, 0);
    stage(realm, "fixed");
    check(v, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all(v, 1);
    stage(realm, "flexible");
    check(v, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all(v, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
    puts("min-content flexible columns pixels and hits passed");
    return 0;
}
