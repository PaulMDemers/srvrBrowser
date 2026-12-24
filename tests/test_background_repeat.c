#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { REPEATED, SINGLE, SPACED };

/* An 8x6 tile in a 28x14 box leaves 2px between adjacent tiles in
 * either direction for space. A single tile starts at (3, 4). */
static int inside(int at, int offset, int tile, int mode, int scale) {
    if (mode == SINGLE) return at >= offset*scale && at < (offset+tile)*scale;
    if (mode == SPACED) return at % ((tile+2)*scale) < tile*scale;
    return 1;
}

static void pattern(const char *rules, int horizontal, int vertical, int mutate) {
    char html[1200];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:blue}section{background-repeat:repeat-y}"
        "div{width:28px;height:14px;background-color:rgba(255,0,0,.5);"
        "background-image:linear-gradient(yellow,yellow);background-size:8px 6px;"
        "background-position:3px 4px;%s}.other{--mode:no-repeat space}</style>"
        "<section><div id=box></div></section>", rules);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n) && !sb_view_layout(v, 28));
    size_t index = 0;
    while (index < v->doc.count && strcmp(v->doc.nodes[index].id, "box")) ++index;
    assert(index < v->doc.count);
    for (int state = 0; state < (mutate ? 3 : 1); ++state) {
        if (state) assert(!sb_document_update(v, index, state == 1 ? "other" : "", NULL));
        for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
            int s = z*d, w = 28*z, h = 14*z, stride = 28*s + 1;
            uint32_t pixels[113*56] = {0};
            struct desk_canvas canvas;
            assert(!sb_view_set_zoom(v, z*100) && !sb_view_layout(v, w));
            assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, stride, d));
            for (int i = 0; i < 2; ++i) {
                canvas.clip = (struct desk_rect){i*9, 0, i ? w-9 : 9, h};
                assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,w,h}, 0));
            }
            for (int y = 0; y < h*d; ++y) {
                for (int x = 0; x < w*d; ++x) {
                    int covered = inside(x,3,8,state == 1 ? SINGLE : horizontal,s) &&
                                  inside(y,4,6,state == 1 ? SPACED : vertical,s);
                    uint32_t expected = covered ? 0xffff00 : 0x80007f;
                    if (pixels[y*stride+x] != expected)
                        fprintf(stderr, "%s at %d,%d got %06x expected %06x\n", rules,x,y,pixels[y*stride+x],expected);
                    assert(pixels[y*stride+x] == expected);
                }
                assert(!pixels[y*stride+w*d]);
            }
        }
    }
    sb_view_destroy(v);
}

/* A rounded axis spans the positioning area an integral number of times.
 * Use integer pixel-center comparisons even when each period is fractional. */
static void rounded(int vertical, int length, int request, int count, int origin) {
    char html[640];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:yellow}div{width:%dpx;height:%dpx;"
        "background:linear-gradient(to %s,red 50%%,blue 50%%) %dpx %dpx/%dpx %dpx %s}"
        "</style><div></div>",length,length,vertical ? "bottom" : "right",
        vertical ? 2 : origin,vertical ? origin : 2,vertical ? 8 : request,
        vertical ? request : 8,vertical ? "no-repeat round" : "round no-repeat");
    assert(n > 0 && (size_t)n < sizeof html && length <= 40);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
        int s = z*d, w = length*z, stride = w*d;
        uint32_t pixels[160*160] = {0};
        struct desk_canvas canvas;
        assert(!sb_view_set_zoom(v, z*100) && !sb_view_layout(v, w));
        assert(!desk_canvas_init_scaled(&canvas, pixels, w, w, stride, d));
        for (int i = 0; i < 2; ++i) {
            canvas.clip = (struct desk_rect){i*7,0,i ? w-7 : 7,w};
            assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,w,w}, 0));
        }
        for (int y = 0; y < stride; ++y) for (int x = 0; x < stride; ++x) {
            int axis = vertical ? y : x, other = vertical ? x : y;
            int phase = ((2*(axis-origin*s)+1)*count) % (2*stride);
            if (phase < 0) phase += 2*stride;
            uint32_t expected = other < 2*s || other >= 10*s ? 0xffff00 :
                                phase < stride ? 0xff0000 : 0x0000ff;
            assert(pixels[y*stride+x] == expected);
        }
    }
    sb_view_destroy(v);
}

/* Percentage positioning can put the rounded tile at a fractional physical
 * pixel. Check the smooth ramp, including negative phases and dirty tiles. */
static void rounded_fractional_position(int vertical, int percent) {
    char html[640];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:yellow}div{width:38px;height:38px;"
        "background:linear-gradient(to %s,red,blue) %s/%s %s}"
        "</style><div></div>", vertical ? "bottom" : "right",
        vertical ? "0 var(--position)" : "var(--position) 0",
        vertical ? "8px 19px" : "19px 8px",
        vertical ? "no-repeat round" : "round no-repeat");
    assert(n > 0 && (size_t)n < sizeof html);
    char page[800];
    n = snprintf(page, sizeof page, "<style>:root{--position:%d%%}</style>%s", percent, html);
    assert(n > 0 && (size_t)n < sizeof page);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, page, (size_t)n));
    for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
        int s = z*d, w = 38*z, stride = w*d;
        uint32_t pixels[160*160] = {0};
        struct desk_canvas canvas;
        assert(!sb_view_set_zoom(v, z*100) && !sb_view_layout(v, w));
        assert(!desk_canvas_init_scaled(&canvas, pixels, w, w, stride, d));
        for (int i = 0; i < 2; ++i) {
            canvas.clip = (struct desk_rect){i*7,0,i ? w-7 : 7,w};
            assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,w,w}, 0));
        }
        for (int y = 0; y < stride; ++y) for (int x = 0; x < stride; ++x) {
            int axis = vertical ? y : x, other = vertical ? x : y;
            double t = fmod(axis + 0.5 - 19.0*s*percent/100, 19.0*s);
            if (t < 0) t += 19.0*s;
            int at = (int)llround(t*100), extent = 1900*s;
            int blue = (255*at + extent/2)/extent;
            int red = (255*(extent-at) + extent/2)/extent;
            uint32_t expected = other < 8*s ? (uint32_t)(red<<16 | blue) : 0xffff00;
            if (pixels[y*stride+x] != expected)
                fprintf(stderr, "round position %d%% axis %d z%d d%d at %d,%d got %06x expected %06x\n",
                        percent, vertical, z, d, x, y, pixels[y*stride+x], expected);
            assert(pixels[y*stride+x] == expected);
        }
    }
    sb_view_destroy(v);
}

int main(void) {
    for (int vertical = 0; vertical < 2; ++vertical) {
        rounded_fractional_position(vertical, 25);
        rounded_fractional_position(vertical, 50);
        rounded_fractional_position(vertical, 75);
        rounded(vertical,40,12,3,0);
        rounded(vertical,40,16,3,3);
        rounded(vertical,36,16,2,-4);
        rounded(vertical,32,90,1,5);
    }
    pattern("background-repeat:no-repeat", SINGLE, SINGLE, 0);
    pattern("background-repeat:repeat-x", REPEATED, SINGLE, 0);
    pattern("background-repeat:repeat-y", SINGLE, REPEATED, 0);
    pattern("background-repeat:repeat no-repeat", REPEATED, SINGLE, 0);
    pattern("background-repeat:space", SPACED, SPACED, 0);
    pattern("background-repeat:space no-repeat", SPACED, SINGLE, 0);
    pattern("background-repeat:no-repeat repeat", SINGLE, REPEATED, 0);
    pattern("background-repeat:inherit", SINGLE, REPEATED, 0);
    pattern("background-repeat:var(--mode,space repeat)", SPACED, REPEATED, 1);
    pattern("background-repeat:no-repeat;background-repeat:var(--bad)", REPEATED, REPEATED, 0);
    pattern("background-repeat:repeat-x!important;background-repeat:var(--bad)", REPEATED, SINGLE, 0);
    pattern("background-repeat:space;background-repeat:repeat-x repeat", SPACED, SPACED, 0);
    pattern("background-repeat:space;background-repeat:repeat,repeat", SPACED, SPACED, 0);
    pattern("background-repeat:no-repeat;background:linear-gradient(yellow,yellow);"
            "background-size:8px 6px", REPEATED, REPEATED, 0);
    puts("gradient tile repetition passed");
}
