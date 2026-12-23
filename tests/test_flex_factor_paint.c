#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
/* Fixed expected CSS-pixel rectangles for partial grow, partial shrink with
 * overflow clipping, and independently growing wrapped lines. */
static void check(sb_view *view, int column, int reverse, int mode, int grown, int zoom, int scale) {
    int width = 120 * zoom, height = 120 * zoom;
    int a = mode == 0 ? (grown ? 75 : 25) : mode == 1 ? 65 : 70;
    int b = mode == 0 ? 25 : mode == 1 ? 65 : 70;
    int main_a = reverse ? 100-a : 0;
    int main_b = mode == 2 ? (reverse ? 100-b : 0) : (reverse ? 100-a-b : a);
    int cross_b = mode == 2 ? 10 : 0, cross_size = mode == 2 ? 20 : 10;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    int stride = width * scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / scale / zoom, dy = y / scale / zoom;
        int main = column ? dy : dx, cross = column ? dx : dy;
        uint32_t color = 0xffffff; const char *href = NULL;
        if (x >= width * scale) color = 0xaaaaaaaa;
        else if (main < 100 && cross < cross_size) {
            color = 0xeeeeee;
            if (main >= main_a && main < main_a+a && cross < 10) {
                color = 0xaa0000; href = "one";
            }
            if (main >= main_b && main < main_b+b && cross >= cross_b && cross < cross_b+10) {
                color = 0x0000aa; href = "two";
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
static void all_scales(sb_view *view, int column, int reverse, int mode, int grown) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, column, reverse, mode, grown, zoom, scale);
}
static void test_case(int column, int reverse, int mode) {
    const char *a = mode == 0 ? "flex:.25 1 0px" : mode == 1 ? "flex:0 .25 80px;min-width:0;min-height:0" : "flex:.25 1 60px";
    const char *b = mode == 0 ? "flex-grow:.25;flex-shrink:1;flex-basis:0px" : mode == 1 ? "flex:0 .25 80px;min-width:0;min-height:0" : "flex:.25 1 60px";
    char html[1200];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:white}.parent{display:flex;flex-direction:%s%s;"
        "flex-wrap:%s;align-content:start;width:%dpx;height:%dpx;overflow:hidden;background:#eeeeee}"
        "a{display:block;%s:10px}.one{%s;background:#aa0000}.two{%s;background:#0000aa}"
        ".parent.grown .one{flex-grow:.75}</style><div id=parent class=parent>"
        "<a class=one href=one></a><a class=two href=two></a></div>",
        column ? "column" : "row", reverse ? "-reverse" : "", mode == 2 ? "wrap" : "nowrap",
        column ? (mode == 2 ? 20 : 10) : 100, column ? 100 : (mode == 2 ? 20 : 10),
        column ? "width" : "height", a, b);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 120));
    all_scales(view, column, reverse, mode, 0);
    if (mode == 0) {
        const char script[] = "function grow(){let n=document.querySelector('#parent');"
            "n.className='parent grown';return n.className==='parent grown';}"
            "function reset(){let n=document.querySelector('#parent');n.className='parent';"
            "return n.className==='parent';}";
        sb_script_realm *realm = NULL; sb_script_result result = {0};
        assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
        sb_script_result_dispose(&result);
        stage(realm, "grow"); check(view, column, reverse, mode, 0, 1, 1);
        assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, column, reverse, mode, 1);
        stage(realm, "reset"); check(view, column, reverse, mode, 1, 1, 1);
        assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, column, reverse, mode, 0);
        assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    }
    sb_view_destroy(view);
}
int main(void) {
    for (int column = 0; column < 2; ++column)
        for (int reverse = 0; reverse < 2; ++reverse)
            for (int mode = 0; mode < 3; ++mode) test_case(column, reverse, mode);
    puts("fractional flex factor pixels passed"); return 0;
}
