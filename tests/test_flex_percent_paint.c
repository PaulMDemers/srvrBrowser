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
/* Cumulative main-axis edges are calculated independently as fractions of
 * the physical container size. The third 50% item wraps to the next line. */
static void check(sb_view *view, int column, int reverse, int wrap, int grown, int zoom, int scale) {
    int canvas_width = 120 * zoom, canvas_height = 120 * zoom;
    int extent = (grown ? 104 : 103) * zoom, cross_extent = (wrap ? 20 : 10) * zoom;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, canvas_width));
    int stride = canvas_width * scale + 3;
    size_t count = (size_t)stride * canvas_height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, canvas_width, canvas_height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,canvas_width,canvas_height}, 0));
    int low[3], high[3], cross[3] = {0,0,wrap ? 10 * zoom : 0};
    const int eighths[] = {0,1,4,8};
    for (int i = 0; i < 3; ++i) {
        if (wrap) {
            int half = (extent + 1) / 2;
            int first = i != 1;
            low[i] = (first == !reverse) ? 0 : half;
            high[i] = (first == !reverse) ? half : extent;
        } else {
            int a = reverse ? 8-eighths[i+1] : eighths[i];
            int b = reverse ? 8-eighths[i] : eighths[i+1];
            low[i] = (a * extent + 4) / 8;
            high[i] = (b * extent + 4) / 8;
        }
    }
    const uint32_t colors[] = {0xaa0000,0x0000aa,0x008800};
    const char *href[] = {"one","two","three"};
    for (int y = 0; y < canvas_height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / scale, dy = y / scale, main = column ? dy : dx, other = column ? dx : dy;
        uint32_t color = 0xffffff; const char *target = NULL;
        if (x >= canvas_width * scale) color = 0xaaaaaaaa;
        else if (main < extent && other < cross_extent) {
            color = 0xeeeeee;
            for (int i = 0; i < 3; ++i)
                if (main >= low[i] && main < high[i] && other >= cross[i] && other < cross[i]+10*zoom) {
                    color = colors[i]; target = href[i];
                }
        }
        assert(pixels[(size_t)y * stride + x] == color);
        if (scale == 1 && x < canvas_width) {
            size_t hit = sb_view_link_at(view, x, y);
            if (target) assert(hit && !strcmp(sb_view_link_href(view, hit), target));
            else assert(!hit);
        }
    }
    free(pixels);
}
static void all_scales(sb_view *view, int column, int reverse, int wrap, int grown) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, column, reverse, wrap, grown, zoom, scale);
}
static void test_case(int column, int reverse, int wrap) {
    char html[1200];
    const char *a = wrap ? "50%" : "12.5%", *b = wrap ? "50%" : "37.5%";
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:white}.parent{display:flex;flex-direction:%s%s;"
        "flex-wrap:%s;align-content:start;width:%dpx;height:%dpx;background:#eeeeee}"
        ".parent.grown{%s:104px}a{display:block;%s:10px}"
        ".one{flex:0 0 %s;background:#aa0000}.two{flex-basis:%s;flex-shrink:0;background:#0000aa}"
        ".three{flex:0 0 50%%;background:#008800}</style><div id=parent class=parent>"
        "<a class=one href=one></a><a class=two href=two></a><a class=three href=three></a></div>",
        column ? "column" : "row", reverse ? "-reverse" : "", wrap ? "wrap" : "nowrap",
        column ? (wrap ? 20 : 10) : 103, column ? 103 : (wrap ? 20 : 10),
        column ? "height" : "width", column ? "width" : "height", a, b);
    assert(n > 0 && (size_t)n < sizeof html);
    const char script[] = "function grow(){let n=document.querySelector('#parent');"
        "n.className='parent grown';return n.className==='parent grown';}"
        "function reset(){let n=document.querySelector('#parent');n.className='parent';"
        "return n.className==='parent';}";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 120));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all_scales(view, column, reverse, wrap, 0);
    stage(realm, "grow"); check(view, column, reverse, wrap, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all_scales(view, column, reverse, wrap, 1);
    stage(realm, "reset"); check(view, column, reverse, wrap, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all_scales(view, column, reverse, wrap, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    for (int column = 0; column < 2; ++column)
        for (int reverse = 0; reverse < 2; ++reverse)
            for (int wrap = 0; wrap < 2; ++wrap) test_case(column, reverse, wrap);
    puts("fractional percentage flex basis pixels passed"); return 0;
}
