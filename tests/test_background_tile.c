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
/* Distinguish the origin of a half-sized tile from the painting area.
 * The transparent border is 2px, with a further 4px of padding. */
static void box_test(const char *declaration, int origin, int clip) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:blue}section{background-origin:content-box}"
        "div{width:16px;height:8px;border:2px solid transparent;padding:4px;"
        "background:yellow linear-gradient(red,red);%s;}</style><section><div></div></section>",
        declaration);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
        int s = z*d, w = 28*z, h = 20*z, stride = w*d;
        uint32_t pixels[112*80] = {0};
        struct desk_canvas canvas;
        assert(!sb_view_set_zoom(view, z*100) && !sb_view_layout(view, w));
        assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, stride, d));
        assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,w,h}, 0));
        for (int y = 0; y < h*d; ++y) for (int x = 0; x < w*d; ++x) {
            int painted = x >= clip*s && x < (28-clip)*s && y >= clip*s && y < (20-clip)*s;
            int tile = x >= origin*s && x < 14*s && y >= origin*s && y < 10*s;
            uint32_t expected = !painted ? 0x0000ff : tile ? 0xff0000 : 0xffff00;
            if (pixels[y*stride+x] != expected)
                fprintf(stderr, "%s at %d,%d got %06x expected %06x\n",declaration,x,y,pixels[y*stride+x],expected);
            assert(pixels[y*stride+x] == expected);
        }
    }
    sb_view_destroy(view);
}

#define HALF "background-size:50% 50%;background-repeat:no-repeat"
static void boxes(void) {
    const char *names[] = {"border-box","padding-box","content-box"};
    const int inset[] = {0,2,6};
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
        char rule[192];
        int n = snprintf(rule, sizeof rule, "background-origin:%s;background-clip:%s;%s",names[i],names[j],HALF);
        assert(n > 0 && (size_t)n < sizeof rule);
        box_test(rule, inset[i], inset[j]);
    }
    box_test("background-origin:inherit;" HALF,6,0);
    box_test("background-origin:content-box;background-origin:var(--bad);" HALF,2,0);
    box_test("background-origin:var(--missing,border-box);" HALF,0,0);
    box_test("background-origin:content-box;background:yellow linear-gradient(red,red);" HALF,2,0);
    box_test("background-origin:border-box!important;background:var(--x,yellow linear-gradient(red,red));" HALF,0,0);
    box_test("background:linear-gradient(red,red) left top/50% 50% no-repeat content-box border-box yellow",6,0);
    box_test("background:yellow scroll padding-box 0 0 / 50% 50% no-repeat no-repeat linear-gradient(red,red)",2,2);
    box_test("background:content-box linear-gradient(red,red) no-repeat left top /50% 50% yellow padding-box",6,2);
    box_test("--pos:left top;--size:50% 50%;background:no-repeat linear-gradient(red,red) "
             "var(--pos)/var(--size) border-box padding-box yellow",0,2);
    box_test("background-origin:content-box!important;background:var(--missing,"
             "yellow linear-gradient(red,red) left top/50% 50% no-repeat)",6,0);
    box_test("background:var(--bg);--bg:yellow linear-gradient(red,red) left top/50% 50% "
             "no-repeat padding-box border-box;background-origin:border-box",0,0);
    box_test(HALF ";background:yellow / 8px;background:blue center/;background:blue left/20%/30%;"
             "background:blue no-repeat repeat-x;background:blue content-box border-box padding-box;"
             "background:blue center/-1px;background:blue center top 5px 7px",2,0);
}

int main(void) {
    boxes();
    check("background-size:8px;background-position:right 2px top",8,14,0,0);
    check("background-size:8px;background-position:center right 25%",8,12,0,0);
    check("background-size:8px;background-position:bottom 1px center",8,8,0,0);
    check("background-size:8px;background-position:var(--pos,top right calc(25% - 1px))",8,13,0,0);
    check("background-size:8px;background-position:bottom left -3px",8,-3,0,0);
    check("background-size:8px;background-position:2px top;background-position:left 3px right;"
          "background-position:center 3px top;background-position:2px right 3px;"
          "background-position:right 3px 4px",8,2,0,0);
    check("background:top right 2px/8px " BANDS,8,14,0,0);
    check("background:" BANDS " right 2px top 0 / 8px repeat-x",8,14,0,0);
    check("background:var(--offset,2px) top/var(--w,8px) " BANDS " repeat",8,2,0,1);
    check("background:rgb(0 0 0 / 25%) center/8px auto " BANDS,8,8,0,0);
    check("background-size:8px!important;background:var(--bg);--bg:" BANDS " 2px 0/12px",8,2,0,0);
    check("background-position:2px 0!important;background:" BANDS " center/8px",8,2,0,0);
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
