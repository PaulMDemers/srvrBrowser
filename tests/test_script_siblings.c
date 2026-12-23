#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The first link follows the second visually after the update. Selectors,
 * focus traversal and stable handles must still follow the document. */
static const char html[] =
    "<style>body{margin:0;background:white}a{display:block;width:20px;height:16px}"
    ".row{display:flex;width:100px;height:16px;background:#eeeeee}"
    ".one{background:#aa0000}.two{background:#0000aa}.bar{width:100px;height:8px;"
    "background:#555555}.tail a{display:none;background:#660099}"
    ".active{gap:10%}.active > .one{order:2}"
    ".active > .one + .two{margin-left:10%}"
    ".active + .bar{background:#008800}"
    ".active ~ .tail > a{display:block}"
    "@media (max-width:110px){.active + .bar ~ .tail a{margin-left:25px}}"
    "</style><div class=row id=row><a class=one href=one></a>\n<!-- gap -->"
    "<a class=two href=two></a></div>\n<!-- bar -->"
    "<div class=bar></div><div hidden></div><div class=tail><a href=three></a></div>";

static const char script[] =
    "let row=document.getElementById('row');"
    "function activate(){row.className='row active';return row.className==='row active';}"
    "function reset(){row.className='row';return row.className==='row';}";

static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

/* Independent rectangles in CSS pixels, including space between the links
 * and the media-dependent offset on the last row. */
static void check(sb_view *v, int width, int zoom, int active) {
    int w = width * zoom, h = 44 * zoom;
    assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, w));
    assert(sb_view_height(v) == (active ? 40 : 24) * zoom);
    for (int scale = 1; scale <= 2; ++scale) {
        int stride = w * scale + 3;
        size_t count = (size_t)stride * h * scale;
        uint32_t *pixels = malloc(count * sizeof *pixels);
        assert(pixels);
        for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, stride, scale));
        assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, w, h}, 0));
        for (int y = 0; y < h * scale; ++y) for (int x = 0; x < stride; ++x) {
            int dx = x / scale / zoom, dy = y / scale / zoom;
            int one_x = active ? 40 : 0, two_x = active ? 10 : 20;
            int tail = width <= 110 ? 25 : 0;
            uint32_t color = 0xffffff;
            const char *href = NULL;
            if (x >= w * scale) color = 0xaaaaaaaa;
            else if (dy < 16 && dx < 100) {
                color = 0xeeeeee;
                if (dx >= one_x && dx < one_x + 20) { color = 0xaa0000; href = "one"; }
                if (dx >= two_x && dx < two_x + 20) { color = 0x0000aa; href = "two"; }
            } else if (dy >= 16 && dy < 24 && dx < 100)
                color = active ? 0x008800 : 0x555555;
            else if (active && dy >= 24 && dy < 40 && dx >= tail && dx < tail + 20) {
                color = 0x660099; href = "three";
            }
            assert(pixels[(size_t)y * stride + x] == color);
            if (scale == 1 && x < w) {
                size_t hit = sb_view_link_at(v, x, y);
                if (href) assert(hit && !strcmp(sb_view_link_href(v, hit), href));
                else assert(!hit);
            }
        }
        free(pixels);
    }
}

int main(void) {
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check(v, 120, 1, 0);
    size_t one = sb_view_link_at(v, 5, 5), two = sb_view_link_at(v, 25, 5);
    stage(realm, "activate");
    check(v, 120, 1, 0);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        check(v, 120, zoom, 1);
        check(v, 110, zoom, 1);
    }
    size_t three = sb_view_link_at(v, 60, 60);
    assert(three && sb_view_focus_next(v, 0) == one && sb_view_focus_next(v, 0) == two &&
           sb_view_focus_next(v, 0) == three);
    stage(realm, "reset");
    assert(sb_view_focused_link(v) == three);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK && !sb_view_focused_link(v));
    check(v, 110, 2, 0);
    assert(sb_view_focus_next(v, 0) == one);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
    puts("container class, sibling selector paint and hit testing passed");
    return 0;
}
