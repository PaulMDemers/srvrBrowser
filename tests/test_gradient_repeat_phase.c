#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Check the pixel-center ramp and filtering across a tile boundary. The
 * 40px positioning area and 21px tile produce fractional positions.
 * Clip the same image in two pieces. */
static uint32_t ramp(double sample, int extent) {
    int at = (int)llround(sample * 100), length = extent * 100;
    int blue = (255 * at + length / 2) / length;
    int red = (255 * (length - at) + length / 2) / length;
    return (uint32_t)(red << 16 | blue);
}
static uint32_t filtered_ramp(double sample, int extent) {
    double left;
    if (sample < 0.5) left = 0.5 - sample;
    else if (sample > extent - 0.5) left = extent - sample + 0.5;
    else return ramp(sample, extent);
    uint32_t a = ramp(extent - 0.5, extent), b = ramp(0.5, extent), result = 0;
    for (int shift = 0; shift < 24; shift += 8)
        result |= (uint32_t)llround(((a >> shift) & 255) * left +
                                   ((b >> shift) & 255) * (1 - left)) << shift;
    return result;
}
static void check(int vertical, int percent, int both) {
    char html[768];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:yellow}div{width:40px;height:40px;"
        "background-image:linear-gradient(to %s,red,blue);"
        "background-position:%d%% %d%%;background-size:%s;background-repeat:%s}"
        "</style><div></div>", vertical ? "bottom" : "right",
        vertical ? 0 : percent, vertical ? percent : 0,
        vertical ? "8px 21px" : "21px 8px",
        both ? "repeat" : vertical ? "no-repeat repeat" : "repeat no-repeat");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    for (int zoom = 1; zoom <= 2; ++zoom) for (int density = 1; density <= 2; ++density) {
        int s = zoom * density, size = 40 * zoom, stride = size * density;
        uint32_t pixels[160 * 160] = {0};
        struct desk_canvas canvas;
        assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, size));
        assert(!desk_canvas_init_scaled(&canvas, pixels, size, size, stride, density));
        for (int part = 0; part < 2; ++part) {
            canvas.clip = (struct desk_rect){part * 7, 0, part ? size - 7 : 7, size};
            assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, size, size}, 0));
        }
        for (int y = 0; y < stride; ++y) for (int x = 0; x < stride; ++x) {
            int axis = vertical ? y : x, other = vertical ? x : y;
            double t = fmod(axis + 0.5 - 19.0 * s * percent / 100, 21.0 * s);
            if (t < 0) t += 21.0 * s;
            uint32_t expected = !both && other >= 8 * s ? 0xffff00 : filtered_ramp(t, 21 * s);
            if (pixels[y * stride + x] != expected)
                fprintf(stderr, "axis %d pos %d both %d zoom %d density %d at %d,%d: %06x != %06x\n",
                        vertical, percent, both, zoom, density, x, y,
                        pixels[y * stride + x], expected);
            assert(pixels[y * stride + x] == expected);
        }
    }
    sb_view_destroy(v);
}

int main(void) {
    static const int positions[] = {-25, 0, 25, 50, 75, 100, 125};
    for (int vertical = 0; vertical < 2; ++vertical)
        for (int both = 0; both < 2; ++both)
            for (size_t i = 0; i < sizeof positions / sizeof positions[0]; ++i)
                check(vertical, positions[i], both);
    puts("fractional gradient repeat phase passed");
    return 0;
}
