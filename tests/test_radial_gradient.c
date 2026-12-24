#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The visible 20x12 content box cuts into the 24x16 padding box.
 * Radius squares allow exact comparisons, including corner extents. */
static void shape(const char *prelude, int cx, int cy, int rx2, int ry2, int repeat) {
    char html[768];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}div{--first:transparent;width:20px;height:12px;padding:2px;"
        "border:solid transparent;border-width:1px 2px 3px 4px;"
        "background:yellow %sradial-gradient(%svar(--first) 0%% 50%%,blue 50%% 100%%);"
        "background-clip:content-box}</style><div></div>", repeat ? "repeating-" : "", prelude);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
        int s = z*d, w = 30*z, h = 20*z, stride = w*d + 1;
        uint32_t pixels[121*80] = {0};
        assert(!sb_view_set_zoom(v, z*100) && !sb_view_layout(v, w));
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, stride, d));
        for (int i = 0; i < 2; ++i) {
            canvas.clip = (struct desk_rect){i*11, 0, i ? w-11 : 11, h};
            assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,w,h}, 0));
        }
        for (int y = 0; y < h*d; ++y) {
            for (int x = 0; x < w*d; ++x) {
                uint32_t expected = 0xffffff;
                if (x >= 6*s && x < 26*s && y >= 3*s && y < 15*s) {
                    int64_t u = 2*x + 1 - 2*(4+cx)*s, vpos = 2*y + 1 - 2*(1+cy)*s;
                    int64_t sum = u*u*ry2 + vpos*vpos*rx2;
                    int64_t unit = (int64_t)s*s*rx2*ry2;
                    int ring = 1;
                    if (repeat) while (sum >= ring*ring*unit) ++ring;
                    expected = repeat ? (ring % 2 ? 0xffff00 : 0x0000ff) :
                               sum < unit ? 0xffff00 : 0x0000ff;
                }
                if (pixels[y*stride+x] != expected)
                    fprintf(stderr, "%s at %d,%d zoom %d density %d: #%06x expected #%06x\n",
                            prelude,x,y,z,d,pixels[y*stride+x],expected);
                assert(pixels[y*stride+x] == expected);
            }
            assert(!pixels[y*stride+w*d]);
        }
    }
    sb_view_destroy(v);
}

static void invalid(void) {
    const char html[] = "<style>body{margin:0}div{height:10px;background:green;"
        "background:radial-gradient(circle 50%,red,red);"
        "background:radial-gradient(circle 3px 4px,red,red);"
        "background:radial-gradient(ellipse 4px,red,red);"
        "background:radial-gradient(ellipse -1px 2px,red,red);"
        "background:radial-gradient(at top bottom,red,red);"
        "background:radial-gradient(circle circle,red,red);"
        "background:radial-gradient(closest-side farthest-side,red,red);"
        "background:radial-gradient(at,red,red)}</style><div></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, sizeof html-1) && !sb_view_layout(v, 10));
    uint32_t pixels[100] = {0};
    struct desk_canvas c;
    assert(!desk_canvas_init_scaled(&c, pixels, 10, 10, 10, 1));
    assert(!sb_srvrui_paint(v, &c, (struct desk_rect){0,0,10,10}, 0));
    for (int i = 0; i < 100; ++i) assert(pixels[i] == 0x008000);
    sb_view_destroy(v);
}
int main(void) {
    shape("",12,8,288,128,0);
    shape("circle,",12,8,208,208,0);
    shape("circle closest-side at 25% 50%,",6,8,36,36,0);
    shape("farthest-side ellipse at 25% 50%,",6,8,324,64,0);
    shape("closest-corner at 25% 75%,",6,12,72,32,0);
    shape("circle 10px at left top,",0,0,100,100,0);
    shape("50% 6px at right 6px bottom 4px,",18,12,144,36,0);
    shape("ellipse 8px 4px at calc(50% - 2px) 8px,",10,8,64,16,0);
    shape("circle 4px,",12,8,16,16,1);
    shape("0px 4px,",12,8,0,16,0);
    shape("10px 0px,",12,8,100,0,0);
    invalid();
    puts("radial gradients passed");
}
