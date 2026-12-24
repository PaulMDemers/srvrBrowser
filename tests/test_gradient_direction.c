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
/* The clipped content is 18x7 inside a 24x12 padding box with a
 * transparent border. The gradient is positioned against the padding
 * box even when a dirty tile cuts across its hard stop. */
static void diagonal(const char *direction, int corner, int reverse_x, int reverse_y) {
    char html[640];
    int length = snprintf(html, sizeof html,
        "<style>body{margin:0;--direction:%s}div{width:18px;height:7px;"
        "padding:2px 4px 3px 2px;border:solid transparent;border-width:1px 2px 3px 4px;"
        "background:linear-gradient(var(--direction),red 0%% calc(50%% + 0px),blue 50%%);"
        "background-clip:content-box}</style><div></div>", direction);
    assert(length > 0 && (size_t)length < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)length));
    for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
        int s = z*d, w = 30*z, h = 16*z, stride = w*d + 1;
        uint32_t pixels[121 * 64] = {0};
        struct desk_canvas canvas;
        assert(!sb_view_set_zoom(v, z*100) && !sb_view_layout(v, w));
        assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, stride, d));
        for (int tile = 0; tile < 2; ++tile) {
            canvas.clip = (struct desk_rect){tile * 13, 0, tile ? w - 13 : 13, h};
            assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,w,h}, 0));
        }
        for (int y = 0; y < h*d; ++y) {
            for (int x = 0; x < w*d; ++x) {
                uint32_t expected = 0xffffff;
                if (x >= 6*s && x < 24*s && y >= 3*s && y < 10*s) {
                    int u = x - 4*s, t = y - s;
                    if (reverse_x) u = 24*s - 1 - u;
                    if (reverse_y) t = 12*s - 1 - t;
                    int before = corner ? u + 2*t < 24*s - 1 : u + t + 1 < 18*s;
                    expected = before ? 0xff0000 : 0x0000ff;
                }
                if (pixels[y*stride+x] != expected)
                    fprintf(stderr, "%s z%d d%d at %d,%d expected #%06x got #%06x\n",
                            direction, z, d, x, y, expected, pixels[y*stride+x]);
                assert(pixels[y*stride+x] == expected);
            }
            assert(!pixels[y*stride+w*d]);
        }
    }
    sb_view_destroy(v);
}

static void repeating_canvas(void) {
    const char html[] = "<style>body{margin:0;background:repeating-linear-gradient(30deg,"
                        "red 0px 5px,blue 5px 10px)}</style>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, sizeof html - 1));
    for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
        int s = z*d, w = 40*z, h = 24*z;
        assert(!sb_view_set_zoom(v, z*100) && !sb_view_layout(v, w));
        uint32_t pixels[160 * 96] = {0};
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, w*d, d));
        assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,w,h}, 0));
        for (int y = 0; y < h*d; ++y) for (int x = 0; x < w*d; ++x) {
            double distance = (x + 0.5) * 0.5 + (h*d - 0.5 - y) * 0.8660254037844386;
            int stripe = (int)(distance / (5*s));
            assert(pixels[y*w*d+x] == (stripe % 2 ? 0x0000ff : 0xff0000));
        }
    }
    sb_view_destroy(v);
}

/* The first fade sees two different backdrops along each row. The next
 * layer has its own translucent background color below the gradient. */
static void transparent_stops(int shorthand) {
    const char *html = shorthand ? "<style>body{margin:0;--layer:linear-gradient(to right,blue 50%,transparent 50%);"
        "background:yellow var(--layer);background:red green}"
        "div{height:8px;--clear:transparent;background:linear-gradient(red,var(--clear))}"
        ".bands{background:repeating-linear-gradient(to right,"
        "transparent 0 2px,#00ff0088 2px 4px) #0008;background:none none}</style><div></div><div class=bands></div>" :
        "<style>body{margin:0;background-color:yellow;"
        "background-image:linear-gradient(to right,blue 50%,transparent 50%)}"
        "div{height:8px;--clear:transparent;background:linear-gradient(red,var(--clear))}"
        ".bands{background-color:#0008;background-image:repeating-linear-gradient(to right,"
        "transparent 0 2px,#00ff0088 2px 4px)}</style><div></div><div class=bands></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
        int s = z*d, w = 16*z, h = 20*z, stride = w*d + 1;
        uint32_t pixels[65*80] = {0};
        struct desk_canvas canvas;
        assert(!sb_view_set_zoom(v, z*100) && !sb_view_layout(v, w));
        assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, stride, d));
        for (int i = 0; i < 2; ++i) {
            canvas.clip = (struct desk_rect){0, i*5, w, i ? h-5 : 5};
            assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,w,h}, 0));
        }
        for (int y = 0; y < h*d; ++y) for (int x = 0; x < w*d; ++x) {
            int blue = x < 8*s;
            uint32_t expected = blue ? 0x0000ff : 0xffff00;
            if (y < 8*s) {
                unsigned t = ((2*y+1)*255 + 8*s)/(16*s);
                expected = blue ? ((255-t) << 16) | t : 0xff0000 | (t << 8);
            } else if (y < 16*s) {
                int green = (x / (2*s)) % 2;
                expected = blue ? (green ? 0x008838 : 0x000077) :
                                  (green ? 0x38c000 : 0x777700);
            }
            if (pixels[y*stride+x] != expected)
                fprintf(stderr,"alpha %d,%d at %d: got #%06x expected #%06x\n",
                        x,y,s,pixels[y*stride+x],expected);
            assert(pixels[y*stride+x] == expected);
        }
    }
    sb_view_destroy(v);
}

int main(void) {
    transparent_stops(0);
    transparent_stops(1);
    repeating_canvas();
    diagonal("to top right", 1, 0, 1);
    diagonal("to left bottom", 1, 1, 0);
    diagonal("to bottom right", 1, 0, 0);
    diagonal("to left top", 1, 1, 1);
    diagonal("45deg", 0, 0, 1);
    diagonal("150grad", 0, 0, 0);
    diagonal("-.375turn", 0, 1, 0);
    diagonal("-0.785398163rad", 0, 1, 1);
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
