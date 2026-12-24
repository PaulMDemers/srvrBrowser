#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { WIDTH = 32, HEIGHT = 20, MAX_SCALE = 4 };

/* The content or padding box is 20x10 at (4,1). Check the painted
 * dimensions, adjacent edges, interior, outside and row padding. */
static void check(const char *rules, const char *contents, int clipped) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;border-color:red green blue currentColor;color:purple}.a{width:20px;height:10px;background:yellow;%s}"
        ".b{position:absolute;left:-1px;right:0;top:-2px;bottom:0;background:lime}</style>"
        "<div class=a>%s</div>", rules, contents);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
        int w = WIDTH * z, h = HEIGHT * z, stride = w * d + 1;
        uint32_t pixels[(WIDTH * MAX_SCALE + 1) * HEIGHT * MAX_SCALE];
        memset(pixels, 0xa5, sizeof pixels);
        struct desk_canvas canvas;
        assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, w));
        assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, stride, d));
        assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,w,h}, 0));
        for (int j = 0; j < h * d; ++j) {
            for (int i = 0; i < w * d; ++i) {
                int x = i / (d * z), y = j / (d * z);
                uint32_t expected = x >= 26 || y >= 14 ? 0xffffff :
                                    y < 1 ? 0xff0000 : y >= 11 ? 0x0000ff :
                                    x < 4 ? 0x000000 : x >= 24 ? 0x008000 :
                                    clipped ? 0x00ff00 : 0xffff00;
                uint32_t actual = pixels[j * stride + i];
                if (expected != actual)
                    fprintf(stderr, "%s (%d,%d) expected #%06x got #%06x\n", rules, i, j, expected, actual);
                assert(actual == expected);
            }
            assert(pixels[j * stride + w * d] == 0xa5a5a5a5);
        }
    }
    sb_view_destroy(v);
}
int main(void) {
    check("border-style:solid;border-width:1px 2px 3px 4px;border-color:red green blue black",
          "", 0);
    check("border-left-width:4px!important;border:1px solid red;border-right:green solid 2px;"
          "border-bottom:solid medium blue;color:black;border-left-color:currentcolor;"
          "border-width:8px bogus;border-style:none solid inherit;border-color:red green bogus;"
          "border-bottom:solid none;box-sizing:border-box;width:26px;height:14px", "", 0);
    check("border-width:1px 2px 3px;border-left-width:4px;border-style:solid none;"
          "border-right-style:solid;border-left-style:solid;border-color:red green;"
          "border-bottom-color:rgb(0, 0, 255);border-left-color:black;"
          "position:relative;overflow:hidden;padding:2px;box-sizing:border-box;width:26px;height:14px",
          "<div class=b></div>", 1);
    check("border:solid 1px;border-width:1px 2px 3px 4px;border-color:inherit;color:black;"
          "border-right:unset;border-right-width:2px;border-right-color:inherit;"
          "border-right-style:solid;background-clip:padding-box", "", 0);
    puts("physical border sides passed");
}
