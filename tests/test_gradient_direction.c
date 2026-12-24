#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <srvr_browser/srvrui.h>

static void direction(const char *gradient, int vertical, int reverse, int positioned, int scale) {
    char html[512];
    int n = snprintf(html, sizeof html, "<style>body{margin:0}.box{width:20px;height:20px;background:%s}</style><div class=box></div>", gradient);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 20));
    uint32_t pixels[1600] = {0}; struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, 20, 20, 20 * scale, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,20,20}, 0));
    int samples[] = {0, 10, 19};
    for (int i = 0; i < 3; ++i) {
        int at = samples[i] * scale, x = vertical ? 10 * scale : at, y = vertical ? at : 10 * scale;
        uint32_t pixel = pixels[y * 20 * scale + x];
        int t = reverse ? 20 * scale - 1 - at : at;
        int span = (positioned ? 10 : 20) * scale;
        int blue = ((t * 2 + 1) * 255 + span) / (2 * span);
        if (blue > 255) blue = 255;
        int red = 255 - blue;
        int dr = (int)((pixel >> 16) & 255) - red;
        int db = (int)(pixel & 255) - blue;
        if (dr < -1 || dr > 1 || db < -1 || db > 1 || (pixel & 0xff00))
            fprintf(stderr, "%s at %d: got #%06x, expected #%02x00%02x\n", gradient, at, pixel, red, blue);
        assert(dr >= -1 && dr <= 1 && db >= -1 && db <= 1 && !(pixel & 0xff00));
    }
    sb_view_destroy(view);
}
static void repeating(void) {
    const char *html = "<style>body{margin:0}.box{width:20px;height:20px;"
        "background:repeating-linear-gradient(to left,red 0px,red 5px,blue 5px,blue 10px)}"
        "</style><div class=box></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 20));
    uint32_t pixels[400] = {0}; struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, 20, 20, 20, 1));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,20,20}, 0));
    for (int x = 0; x < 20; ++x)
        assert(pixels[10 * 20 + x] == ((19 - x) % 10 < 5 ? 0xff0000 : 0x0000ff));
    sb_view_destroy(view);
}
static void calculated_stops(void) {
    const char html[] = "<style>body{margin:0}.g{--cut:calc(50% - 2px);height:6px;"
        "background:linear-gradient(to right,red calc(-5px),red var(--cut),blue var(--cut),"
        "blue calc(150% - 1px))}</style><div class=g></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, sizeof html - 1));
    const int widths[] = {21, 32};
    for (int z = 1; z <= 2; ++z) for (int scale = 1; scale <= 2; ++scale) {
        assert(!sb_view_set_zoom(v, z * 100));
        for (int i = 0; i < 2; ++i) {
            int width = widths[i] * z, h = 6 * z, stride = width * scale + 1;
            assert(!sb_view_layout(v, width));
            uint32_t pixels[129 * 24] = {0};
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas, pixels, width, h, stride, scale));
            struct desk_rect frame = {0, 0, width, h};
            canvas.clip = (struct desk_rect){0, 0, width / 2, h};
            assert(!sb_srvrui_paint(v, &canvas, frame, 0));
            canvas.clip = (struct desk_rect){width / 2, 0, width - width / 2, h};
            assert(!sb_srvrui_paint(v, &canvas, frame, 0));
            for (int y = 0; y < h * scale; ++y) {
                for (int x = 0; x < width * scale; ++x) {
                    uint32_t color = 2 * x + 1 < (width - 4 * z) * scale ? 0xff0000 : 0x0000ff;
                    assert(pixels[y * stride + x] == color);
                }
                assert(!pixels[y * stride + width * scale]);
            }
        }
    }
    sb_view_destroy(v);
}
static void two_position_bands(void) {
    const char html[] = "<style>body{margin:0}.g{height:10px;"
        "background:linear-gradient(to right,blue -20px 50%,green 50% 101%)}"
        ".h{height:10px;background:linear-gradient(to right,red -10% 37.5%,"
        "blue calc(50% - 5px) calc(50% + 5px),red 62.5% 130%)}</style>"
        "<div class=g></div><div class=h></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, sizeof html - 1) && !sb_view_layout(v, 40));
    for (int scale = 1; scale <= 2; ++scale) {
        uint32_t pixels[80 * 40] = {0};
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, 40, 20, 40 * scale, scale));
        assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
        for (int y = 0; y < 20 * scale; ++y) for (int x = 0; x < 40 * scale; ++x) {
            uint32_t expected = y < 10 * scale ? (x < 20 * scale ? 0x0000ff : 0x008000) :
                (x >= 15 * scale && x < 25 * scale ? 0x0000ff : 0xff0000);
            assert(pixels[y * 40 * scale + x] == expected);
        }
    }
    sb_view_destroy(v);
}
int main(void) {
    two_position_bands();
    calculated_stops();
    for (int scale = 1; scale <= 2; ++scale) {
        direction("linear-gradient(to right,red,blue)", 0, 0, 0, scale);
        direction("linear-gradient(to left,red,blue)", 0, 1, 0, scale);
        direction("linear-gradient(to top,red,blue)", 1, 1, 0, scale);
        direction("linear-gradient(to bottom,red,blue)", 1, 0, 0, scale);
        direction("linear-gradient(270deg,red,blue)", 0, 1, 0, scale);
        direction("linear-gradient(0deg,red,blue)", 1, 1, 0, scale);
        direction("linear-gradient(90deg,red,blue)", 0, 0, 0, scale);
        direction("linear-gradient(180deg,red,blue)", 1, 0, 0, scale);
        direction("linear-gradient(-90deg,red,blue)", 0, 1, 0, scale);
        direction("linear-gradient(.25turn,red,blue)", 0, 0, 0, scale);
        direction("linear-gradient(200grad,red,blue)", 1, 0, 0, scale);
        direction("linear-gradient(to left,red 0px,blue 10px)", 0, 1, 1, scale);
    }
    repeating();
    puts("gradient directions passed");
}
