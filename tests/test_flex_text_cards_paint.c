#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    int width = 0;
    for (const char *p = text; *p; ++p) width += *p == ' ' ? size / 4 : size / 2;
    return (sb_metrics){width, size, 0};
}

/* Mixed fixed/text children with padded text, checked as pixels and links. */
static void mixed_paint(void) {
    const char html[] = "<style>body{margin:0;background:white}#g{display:flex;gap:10px;flex-wrap:wrap;"
        "align-content:start;font-size:20px;line-height:20px;background:white}a{display:block}"
        "#a{background:#aa0000;color:#aa0000}#b{background:#00aa00;color:#00aa00}"
        "#c{background:#0000aa;color:#0000aa}.pic{width:70px;height:10px}"
        ".title{padding-left:5px;padding-right:5px}</style><div id=g>"
        "<a id=a href=one><div class=pic></div><div class=title>00000 00000</div></a>"
        "<a id=b href=two><div class=pic></div><div class=title>00000 00000</div></a>"
        "<a id=c href=three><div class=pic></div><div class=title>00000 00000</div></a></div>";
    sb_view *view = sb_view_create(measure,NULL,NULL);
    assert(view && !sb_view_load_html(view,html,sizeof html - 1));
    const uint32_t colors[] = {0xaa0000,0x00aa00,0x0000aa};
    const char *hrefs[] = {"one","two","three"};
    const int left[] = {0,125,0}, top[] = {0,0,40};
    for (int z = 1; z <= 2; ++z) for (int scale = 1; scale <= 2; ++scale) {
        int width = 240*z, height = 70*z, stride = width*scale + 3;
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,width));
        size_t count = (size_t)stride * height * scale;
        uint32_t *pixels = malloc(count*sizeof *pixels);
        assert(pixels);
        for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas,pixels,width,height,stride,scale));
        assert(!sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0));
        for (int y = 0; y < height*scale; ++y) for (int x = 0; x < stride; ++x) {
            int dx = x/scale, dy = y/scale;
            uint32_t expected = x >= width*scale ? 0xaaaaaaaa : 0xffffff;
            const char *target = NULL;
            if (x < width*scale) for (int k = 0; k < 3; ++k)
                if (dx >= left[k]*z && dx < (left[k]+115)*z && dy >= top[k]*z && dy < (top[k]+30)*z) {
                    expected = colors[k]; target = hrefs[k];
                }
            assert(pixels[(size_t)y*stride+x] == expected);
            if (scale == 1 && x < width) {
                size_t hit = sb_view_link_at(view,x,y);
                if (target) assert(hit && !strcmp(sb_view_link_href(view,hit),target));
                else assert(!hit);
            }
        }
        free(pixels);
    }
    sb_view_destroy(view);
}

int main(void) {
    mixed_paint();
    const char html[] = "<style>body{margin:0;background:white}#g{display:flex;gap:10px;flex-wrap:wrap;"
        "align-content:start;font-size:20px;line-height:20px;background:white}a{display:block}"
        "#a{background:#aa0000;color:#aa0000}#b{background:#00aa00;color:#00aa00}"
        "#c{background:#0000aa;color:#0000aa}</style><div id=g>"
        "<a id=a href=one><div>00000 00000</div></a><a id=b href=two><div>00000 00000</div></a>"
        "<a id=c href=three><div>00000 00000</div></a></div>";
    sb_view *view = sb_view_create(measure,NULL,NULL);
    assert(view && !sb_view_load_html(view,html,sizeof html - 1));
    const uint32_t colors[] = {0xaa0000,0x00aa00,0x0000aa};
    const char *hrefs[] = {"one","two","three"};
    const int left[] = {0,115,0}, top[] = {0,0,30};
    for (int z = 1; z <= 2; ++z) for (int scale = 1; scale <= 2; ++scale) {
        int width = 220*z, height = 50*z, stride = width*scale + 3;
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,width));
        size_t count = (size_t)stride * height * scale;
        uint32_t *pixels = malloc(count*sizeof *pixels);
        assert(pixels);
        for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas,pixels,width,height,stride,scale));
        assert(!sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0));
        for (int y = 0; y < height*scale; ++y) for (int x = 0; x < stride; ++x) {
            int dx = x/scale, dy = y/scale;
            uint32_t expected = x >= width*scale ? 0xaaaaaaaa : 0xffffff;
            const char *target = NULL;
            if (x < width*scale) for (int i = 0; i < 3; ++i)
                if (dx >= left[i]*z && dx < (left[i]+105)*z && dy >= top[i]*z && dy < (top[i]+20)*z) {
                    expected = colors[i]; target = hrefs[i];
                }
            assert(pixels[(size_t)y*stride+x] == expected);
            if (scale == 1 && x < width) {
                size_t hit = sb_view_link_at(view,x,y);
                if (target) assert(hit && !strcmp(sb_view_link_href(view,hit),target));
                else assert(!hit);
            }
        }
        free(pixels);
    }
    sb_view_destroy(view);
    puts("text block flex cards paint and hit testing passed");
    return 0;
}
