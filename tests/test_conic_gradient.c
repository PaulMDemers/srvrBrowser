#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Check a quarter-turn tile with the center displaced to (4, 6).
 * Distinguish a rotated gradient from a translated repeat pattern. */
static void quarters(const char *image, int turn, int repeat) {
    char html[900];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:blue}div{width:30px;height:20px;"
        "--layer:%s;background:yellow var(--layer) -2px 3px/16px 12px repeat}</style><div></div>",image);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
        int s = z*d, w = 30*z, h = 20*z, stride = w*d+1;
        uint32_t pixels[121*80] = {0};
        struct desk_canvas canvas;
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,w));
        assert(!desk_canvas_init_scaled(&canvas,pixels,w,h,stride,d));
        for (int i = 0; i < 2; ++i) {
            canvas.clip = (struct desk_rect){i*9,0,i ? w-9 : 9,h};
            assert(!sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,w,h},0));
        }
        const uint32_t colors[] = {0xff0000,0xffff00,0x008000,0};
        for (int y = 0; y < h*d; ++y) {
            for (int x = 0; x < w*d; ++x) {
                int right = (x+2*s)%(16*s) >= 4*s;
                int bottom = (y+9*s)%(12*s) >= 6*s;
                int quadrant = right ? bottom : 3-bottom;
                uint32_t expected = colors[(quadrant+4-turn)%(repeat ? 2 : 4)];
                if (pixels[y*stride+x] != expected)
                    fprintf(stderr,"%s at %d,%d got %06x expected %06x\n",image,x,y,pixels[y*stride+x],expected);
                assert(pixels[y*stride+x] == expected);
            }
            assert(!pixels[y*stride+w*d]);
        }
    }
    sb_view_destroy(view);
}

static void invalid(void) {
    const char html[] =
        "<style>body{margin:0}div{height:10px;background:lime;"
        "background:conic-gradient(red calc(0 + 25%),red);"
        "background:conic-gradient(red calc(30deg+25%),red);"
        "background:conic-gradient(red max(25%,1px),red);"
        "background:conic-gradient(red min(25%,),red);"
        "background:conic-gradient(red clamp(25%,30%),red);"
        "background:conic-gradient(red 12px,red);"
        "background:conic-gradient(red 30,red);"
        "background:conic-gradient(from 25%,red,red);"
        "background:conic-gradient(to left,red,red);"
        "background:conic-gradient(circle,red,red);"
        "background:conic-gradient(at,red,red);"
        "background:conic-gradient(red 1000000turn,red);"
        "background:conic-gradient(red 0 90deg 180deg,red)}</style><div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view,html,strlen(html)) && !sb_view_layout(view,10));
    uint32_t pixels[100] = {0};
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas,pixels,10,10,10,1));
    assert(!sb_srvrui_paint(view,&canvas,canvas.clip,0));
    for (int i = 0; i < 100; ++i) assert(pixels[i] == 0x00ff00);
    sb_view_destroy(view);
}

int main(void) {
    quarters("conic-gradient(at 25% center,red 0 25%,transparent 0 50%,green 0 75%,black 0)",0,0);
    quarters("conic-gradient(from -90deg at 4px 6px,red 100grad,transparent 0 .5turn,"
             "green 0 4.71238898rad,black 0)",3,0);
    quarters("conic-gradient(from 1.25turn at right 12px bottom 6px,red -10deg 90deg,"
             "transparent 0 180deg,green 0 270deg,black 0 410deg)",1,0);
    quarters("repeating-conic-gradient(from 180deg at 25% center,red 0 90deg,transparent 0 180deg)",2,1);
    quarters("conic-gradient(at 25% center,red min(100grad,30%),transparent 0 calc(.25turn + 25%),"
             "green 0 clamp(25%,max(100grad,270deg),90%),black 0 calc(2turn - 100%))",0,0);
    invalid();
    puts("conic gradients passed");
}
