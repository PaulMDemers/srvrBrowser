#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char html[] = "<style>body{margin:0;background:white}"
    ".parent{position:relative;width:103px;height:30px;background:#eeeeee}"
    ".parent.wide{width:104px}a{display:block;position:absolute;height:10px}"
    ".left{left:0;top:0;width:50%;background:#aa0000}"
    ".right{right:0;top:10px;width:50%;background:#0000aa}"
    ".center{left:0;right:0;top:20px;margin:auto;width:62.5%;background:#008800}"
    "</style><div id=parent class=parent><a class=left href=left></a>"
    "<a class=right href=right></a><a class=center href=center></a></div>";
static const char script[] = "function widen(){let n=document.querySelector('#parent');"
    "n.className='parent wide';return n.className==='parent wide';}"
    "function restore(){let n=document.querySelector('#parent');n.className='parent';"
    "return n.className==='parent';}";

static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
/* Compute the two absolute edges separately in physical pixels. For the
 * centered 5/8-width item those edges are 3/16 and 13/16 of the parent. */
static void check(sb_view *view, int wide, int zoom, int scale) {
    int width = 120 * zoom, height = 35 * zoom, box = (wide ? 104 : 103) * zoom;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    int stride = width * scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
    int half = (box + 1) / 2, center_left = (3 * box + 8) / 16;
    int center_right = (13 * box + 8) / 16;
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / scale, dy = y / scale;
        uint32_t color = 0xffffff; const char *href = NULL;
        if (x >= width * scale) color = 0xaaaaaaaa;
        else if (dx < box && dy < 30 * zoom) {
            color = 0xeeeeee;
            if (dy < 10 * zoom && dx < half) { color = 0xaa0000; href = "left"; }
            else if (dy >= 10 * zoom && dy < 20 * zoom && dx >= half) {
                color = 0x0000aa; href = "right";
            } else if (dy >= 20 * zoom && dx >= center_left && dx < center_right) {
                color = 0x008800; href = "center";
            }
        }
        assert(pixels[(size_t)y * stride + x] == color);
        if (scale == 1 && x < width) {
            size_t hit = sb_view_link_at(view, x, y);
            if (href) assert(hit && !strcmp(sb_view_link_href(view, hit), href));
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
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all_scales(view, 0);
    stage(realm, "widen"); check(view, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, 1);
    stage(realm, "restore"); check(view, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    puts("percentage width snapping pixels passed"); return 0;
}
