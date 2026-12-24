#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define BANDS "linear-gradient(to right,red 50%,blue 50%)"

static void check(const char *rules, int tile, int offset, int canvas_source, int mutate) {
    char html[2048];
    const char *target = canvas_source ? "body" : "div";
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}section{background-size:8px;background-position:2px 0}"
        "%s{width:24px;height:12px;background:yellow %s;%s}"
        ".other{--w:6px;--offset:-3px}</style><body id=body><section><div id=box></div></section></body>",
        target, BANDS, rules);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n) && !sb_view_layout(v, 24));
    size_t index = 0;
    while (index < v->doc.count && strcmp(v->doc.nodes[index].id, canvas_source ? "body" : "box")) ++index;
    assert(index < v->doc.count);
    for (int state = 0; state < (mutate ? 3 : 1); ++state) {
        if (state) assert(!sb_document_update(v, index, state == 1 ? "other" : "", NULL));
        for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
            int s = z*d, w = 24*z, h = 12*z, stride = w*d+1;
            int period = (state == 1 ? 6 : tile)*s;
            int start = (state == 1 ? -3 : offset)*s;
            uint32_t pixels[97*48] = {0};
            assert(!sb_view_set_zoom(v, z*100) && !sb_view_layout(v, w));
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, stride, d));
            for (int i = 0; i < 2; ++i) {
                canvas.clip = (struct desk_rect){i*7, 0, i ? w-7 : 7, h};
                assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,w,h}, 0));
            }
            for (int y = 0; y < h*d; ++y) {
                for (int x = 0; x < w*d; ++x) {
                    int u = period ? ((x-start)%period + period)%period : 0;
                    uint32_t expected = !period ? 0xffff00 : u < period/2 ? 0xff0000 : 0x0000ff;
                    if (pixels[y*stride+x] != expected)
                        fprintf(stderr,"%s at %d,%d state %d got %06x expected %06x\n",
                                rules,x,y,state,pixels[y*stride+x],expected);
                    assert(pixels[y*stride+x] == expected);
                }
                assert(!pixels[y*stride+w*d]);
            }
        }
    }
    sb_view_destroy(v);
}
int main(void) {
    check("background-size:50% auto;background-position:25% top",12,3,0,0);
    check("background-size:150%;background-position:center",36,-6,0,0);
    check("background-size:calc(50% - 2px);background-position:calc(50% + 1px) top",10,8,0,0);
    check("background-size:8px;background-position:right 2px top 0",8,14,0,0);
    check("background-size:8px;background-position:-2px 0",8,-2,1,0);
    check("background-size:0",0,0,0,0);
    check("background-size:auto 0%",0,0,1,0);
    check("background-size:inherit;background-position:inherit",8,2,0,0);
    check("background-size:8px;background-size:-1px;background-position:2px 0;"
          "background-position:top bottom",8,2,0,0);
    check("background-size:8px;background-position:2px 0;background:" BANDS,24,0,0,0);
    check("background-size:8px!important;background-position:2px 0!important;"
          "background:var(--missing," BANDS ")",8,2,0,0);
    check("background-size:8px;background-position:2px 0;background-size:var(--bad);"
          "background-position:var(--bad)",24,0,0,0);
    check("background-size:var(--w,8px);background-position:var(--offset,2px) top",8,2,0,1);
    puts("gradient tile size and position passed");
}
