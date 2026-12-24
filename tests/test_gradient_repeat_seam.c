#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int near_color(uint32_t actual, uint32_t expected, int tolerance) {
    for (int shift = 0; shift < 24; shift += 8) {
        int a = (actual >> shift) & 255, b = (expected >> shift) & 255;
        if (a - b > tolerance || b - a > tolerance) return 0;
    }
    return 1;
}
/* The first wrap is at 15.75 CSS px in an 80px box with a 17px tile.
 * At 1x the pixel covers 3/4 of the last tile and 1/4 of the first;
 * at 2x its center coincides with the wrap. The 99% hard stop lies past
 * the last source pixel center and must not inject a blue sliver. */
static void check(int vertical, int kind, int reverse, int zoom, int density) {
    const char *colors[] = {"red 50%,blue 50%", "red 99%,blue 99%",
                            "rgba(255,0,0,.3),rgba(0,0,255,.8)"};
    char html[768];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:white}div{width:80px;height:80px;"
        "background-color:rgb(40,200,60);background-image:linear-gradient(to %s,%s);"
        "background-size:%s;background-position:%s;background-repeat:%s}"
        "</style><div></div>", vertical ? (reverse ? "top" : "bottom") : (reverse ? "left" : "right"), colors[kind],
        vertical ? "80px 17px" : "17px 80px",
        vertical ? "0 25%" : "25% 0", vertical ? "no-repeat repeat" : "repeat no-repeat");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    int scale = zoom * density, size = 80 * zoom, stride = size * density;
    assert(scale == 1 || scale == 2);
    uint32_t pixels[160 * 160] = {0};
    struct desk_canvas canvas;
    assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, size));
    assert(!desk_canvas_init_scaled(&canvas, pixels, size, size, stride, density));
    for (int part = 0; part < 2; ++part) {
        canvas.clip = (struct desk_rect){part * 16, 0, part ? size - 16 : 16, size};
        assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, size, size}, 0));
    }
    int at = scale == 1 ? 15 : 31, other = 10 * scale;
    uint32_t actual = vertical ? pixels[at * stride + other] : pixels[other * stride + at];
    static const uint32_t expected[3][2] = {{0x4000bf, 0x800080}, {0xff0000, 0xff0000},
                                            {0x2142aa, 0x385a81}};
    uint32_t want = expected[kind][scale - 1];
    if (reverse && kind == 0) want = scale == 1 ? 0xbf0040 : 0x800080;
    int tolerance = kind == 2 ? 1 : 0; /* Chrome's translucent compositing differs by one. */
    if (!near_color(actual, want, tolerance))
        fprintf(stderr, "axis %d kind %d zoom %d density %d: %06x != %06x\n",
                vertical, kind, zoom, density, actual, want);
    assert(near_color(actual, want, tolerance));
    sb_view_destroy(v);
}
int main(void) {
    for (int axis = 0; axis < 2; ++axis)
        for (int kind = 0; kind < 3; ++kind) {
            check(axis, kind, 0, 1, 1);
            check(axis, kind, 0, 1, 2);
            check(axis, kind, 0, 2, 1);
            if (kind == 0) {
                check(axis, kind, 1, 1, 1);
                check(axis, kind, 1, 1, 2);
                check(axis, kind, 1, 2, 1);
            }
        }
    puts("fractional repeated gradient seam filtering passed");
    return 0;
}
