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
int main(void) {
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
