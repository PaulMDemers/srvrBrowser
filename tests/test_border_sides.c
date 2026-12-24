#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { WIDTH = 32, HEIGHT = 20, MAX_SCALE = 4 };

/* Independently sample the corner on a 12x12 subpixel lattice. All
 * test slopes have numerators and denominators dividing 12. */
static uint32_t sample_corner(int x, int y, int width, int height, int bottom, int right) {
    unsigned units = 0;
    for (int i = 0; i < 12; ++i) for (int j = 0; j < 12; ++j) {
        int h = (x * 24 + i * 2 + 1) * height;
        int v = (y * 24 + j * 2 + 1) * width;
        units += h > v ? 2 : h == v;
    }
    return ((units * 255 / 288) << (bottom ? 0 : 16)) |
           (right ? ((288 - units) * 128 / 288) << 8 : 0);
}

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
                if (x < 26 && y < 14 && (x < 4 || x >= 24) && (y < 1 || y >= 11)) {
                    int scale = z * d;
                    expected = sample_corner(x < 4 ? i : 26 * scale - 1 - i,
                                             y < 1 ? j : 14 * scale - 1 - j,
                                             (x < 4 ? 4 : 2) * scale, (y < 1 ? 1 : 3) * scale,
                                             y >= 11, x >= 24);
                }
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
static void variable_reflow(void) {
    const char html[] = "<style>body{margin:0}#wrap{--frame:2px solid blue;--edge:4px}"
        "#wrap.wide{--frame:6px solid green;--edge:9px}"
        "#wrap>div{width:8px;height:5px;border:var(--frame);border-left-width:var(--edge);"
        "background:yellow}#wrap>.next{border:none;background:black}</style>"
        "<div id=wrap><div></div><div class=next></div></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, sizeof html - 1) && !sb_view_layout(v, WIDTH));
    size_t wrap = 0;
    while (wrap < v->doc.count && strcmp(v->doc.nodes[wrap].id, "wrap")) ++wrap;
    assert(wrap < v->doc.count);
    for (int state = 0; state < 3; ++state) {
        int wide = state == 1, edge = wide ? 9 : 4, frame = wide ? 6 : 2;
        assert(!sb_document_update(v, wrap, wide ? "wide" : "", NULL));
        for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
            int stride = WIDTH * z * d;
            uint32_t pixels[WIDTH * HEIGHT * MAX_SCALE * MAX_SCALE];
            struct desk_canvas canvas;
            assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, WIDTH * z));
            assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH * z, HEIGHT * z, stride, d));
            assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,WIDTH * z,HEIGHT * z}, 0));
            for (int j = 0; j < HEIGHT * z * d; ++j) for (int i = 0; i < stride; ++i) {
                int x = i / (z * d), y = j / (z * d), bottom = 2 * frame + 5;
                uint32_t expected = 0xffffff;
                if (x < edge + 8 + frame && y < bottom)
                    expected = x >= edge && x < edge + 8 && y >= frame && y < frame + 5 ?
                               0xffff00 : wide ? 0x008000 : 0x0000ff;
                if (x < 8 && y >= bottom && y < bottom + 5) expected = 0;
                assert(pixels[j * stride + i] == expected);
            }
        }
    }
    sb_view_destroy(v);
}

/* A zero-size box leaves only its border triangle. A dirty tile cuts
 * across the antialiased slope, with a nonzero destination origin. */
static void triangle(void) {
    const char html[] = "<style>body{margin:0}div{width:0;height:0;border:8px solid transparent;"
                        "border-top-color:#f008}</style><div></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, sizeof html - 1) && !sb_view_layout(v, 16));
    for (int d = 1; d <= 2; ++d) {
        uint32_t pixels[40 * 40] = {0};
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, 20, 20, 20 * d, d));
        for (int tile = 0; tile < 2; ++tile) {
            canvas.clip = (struct desk_rect){tile * 7, 0, tile ? 20 - 7 : 7, 20};
            assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){2,2,16,16}, 0));
        }
        for (int y = 0; y < 16 * d; ++y) for (int x = 0; x < 16 * d; ++x) {
            int edge = x < 8 * d ? x : 16 * d - 1 - x;
            uint32_t expected = y < edge ? 0xff7777 : y == edge ? 0xffbbbb : 0xffffff;
            assert(pixels[(y + 2*d)*20*d + x + 2*d] == expected);
        }
    }
    sb_view_destroy(v);
}

int main(void) {
    triangle();
    variable_reflow();
    check("--frame:solid red;--sizes:1px 2px 3px 4px;--colors:red green rgb(0, 0, 255) black;"
          "border:var(--frame);border-width:var(--sizes);border-color:var(--colors)", "", 0);
    check("--s:solid;--w:2px;--left:4px solid black;border-left:var(--left)!important;"
          "border:1px var(--s) red;border-right:var(--w) solid green;border-bottom:var(--none,3px solid blue);"
          "border-left:1px solid red;border-right-color:var(nope)", "", 0);
    check("border:9px solid red;border:var(--missing);border-style:var(--s,solid);"
          "border-top-width:1px;border-right-width:2px;border-left-width:4px;"
          "border-color:var(--colors,inherit);color:black", "", 0);
    check("--bad:1px 2px bogus;--s:solid;--b:blue;border:8px solid green;border-width:var(--bad);"
          "border-top:var(--s) 1px red;border-right-width:var(--r,2px);border-left:4px solid black;"
          "border-bottom-color:var(--b);border-bottom-style:var(--s);border-bottom-color:blue", "", 0);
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
