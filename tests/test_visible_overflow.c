#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 80, HEIGHT = 100 };

/* The flex box is 50 by 50; two nonshrinking children each occupy 40px
 * on the main axis. The wrapper leaves room for vertical overflow. */
static void check(int column, int mode, int ancestor_clip, int density) {
    const char *overflow[] = {"", "overflow:hidden;overflow:visible;", "overflow:hidden;", "overflow:clip;"};
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:white}"
        "#outer{width:%dpx;height:100px;%s}"
        "#flex{display:flex;flex-direction:%s;width:50px;height:50px;background:red;%s}"
        "a{display:block;flex-shrink:0;width:%dpx;height:%dpx}"
        "#first{background:#00aa00}#second{background:#0000aa}</style>"
        "<div id=outer><div id=flex><a id=first href=first></a>"
        "<a id=second href=second></a></div></div>",
        ancestor_clip ? 70 : 80, ancestor_clip ? "overflow:hidden;" : "",
        column ? "column" : "row", overflow[mode], column ? 50 : 40, column ? 40 : 50);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n) && !sb_view_layout(v, WIDTH));
    int stride = WIDTH * density;
    uint32_t *pixels = calloc((size_t)stride * HEIGHT * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH, HEIGHT, stride, density));
    assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
    for (int y = 0; y < HEIGHT; ++y) for (int x = 0; x < WIDTH; ++x) {
        int main = column ? y : x, cross = column ? x : y;
        int inside = main < 80 && cross < 50;
        if (mode >= 2 && main >= 50) inside = 0;
        if (ancestor_clip && x >= 70) inside = 0;
        uint32_t expected = inside ? (main < 40 ? 0x00aa00 : 0x0000aa) : 0xffffff;
        for (int dy = 0; dy < density; ++dy) for (int dx = 0; dx < density; ++dx)
            assert(pixels[(y * density + dy) * stride + x * density + dx] == expected);
        size_t link = sb_view_link_at(v, x, y);
        if (inside) {
            assert(link && !strcmp(sb_view_link_href(v, link), main < 40 ? "first" : "second"));
        } else assert(!link);
    }
    free(pixels);
    sb_view_destroy(v);
}
int main(void) {
    for (int column = 0; column < 2; ++column)
        for (int mode = 0; mode < 4; ++mode)
            for (int ancestor = 0; ancestor < 2; ++ancestor)
                for (int density = 1; density <= 2; ++density)
                    check(column, mode, ancestor, density);
    puts("visible flex overflow paint and hits passed");
    return 0;
}
