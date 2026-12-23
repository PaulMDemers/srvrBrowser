#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *container, *first, *second;
    int width, height, ax, ay, aw, ah, bx, by, bw, bh;
} paint_case;

static void check(const paint_case *t, int zoom, int scale) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:white}.row{display:flex;%s;background:#eeeeee}"
        "a{display:block}#a{%s;background:#aa0000}#b{%s;background:#0000aa}</style>"
        "<div class=row><a id=a href=one></a><a id=b href=two></a></div>",
        t->container, t->first, t->second);
    assert(n > 0 && (size_t)n < sizeof html);
    int width = 110 * zoom, height = 110 * zoom, scroll = 3 * zoom;
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n) && !sb_view_layout(v, width) &&
           !sb_view_set_zoom(v, zoom * 100));
    int stride = width * scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    struct desk_rect clip = {2 * zoom, 2 * zoom, 105 * zoom, 105 * zoom};
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    desk_clip(&canvas, clip);
    struct desk_rect saved = canvas.clip;
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,width,height}, scroll));
    assert(!memcmp(&saved, &canvas.clip, sizeof saved));
    int colored = 0;
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int lx = x / scale, ly = y / scale, dx = lx / zoom, dy = (ly + scroll) / zoom;
        int inside = x < width * scale && lx >= clip.x && lx < clip.x + clip.w &&
                     ly >= clip.y && ly < clip.y + clip.h;
        uint32_t expected = 0xaaaaaaaa; const char *href = NULL;
        if (inside) {
            expected = dx < t->width && dy < t->height ? 0xeeeeee : 0xffffff;
            if (dx >= t->ax && dx < t->ax + t->aw && dy >= t->ay && dy < t->ay + t->ah) {
                expected = 0xaa0000; href = "one"; ++colored;
            }
            if (dx >= t->bx && dx < t->bx + t->bw && dy >= t->by && dy < t->by + t->bh) {
                expected = 0x0000aa; href = "two"; ++colored;
            }
        }
        assert(pixels[(size_t)y * stride + x] == expected);
        if (inside && x % scale == 0 && y % scale == 0) {
            size_t hit = sb_view_link_at(v, lx, ly + scroll);
            if (href) assert(hit && !strcmp(sb_view_link_href(v, hit), href));
            else assert(!hit);
        }
    }
    assert(colored);
    free(pixels); sb_view_destroy(v);
}
int main(void) {
    const paint_case cases[] = {
        {"width:100px;height:20px;gap:10px", "flex:1 1 20px", "flex:3 1 30%",
         100,20, 0,0,30,20, 40,0,60,20},
        {"width:90px;height:20px", "flex:0 1 80px;min-width:70px", "flex:0 1 40px",
         90,20, 0,0,70,20, 70,0,20,20},
        {"width:100px;height:20px;gap:10px;flex-direction:row-reverse", "flex:0 0 20px", "flex:0 0 30%",
         100,20, 80,0,20,20, 40,0,30,20},
        {"width:100px;height:25px;gap:5px;flex-wrap:wrap", "flex:1 1 60px;height:10px", "flex:1 1 50px;height:10px",
         100,25, 0,0,100,10, 0,15,100,10},
        {"width:20px;height:90px;flex-direction:column", "flex:0 1 80px", "flex:0 2 40px",
         20,90, 0,0,20,65, 0,65,20,25},
        {"width:20px;height:100px;gap:10px;flex-direction:column", "flex:1 1 20px", "flex:3 1 30%",
         20,100, 0,0,20,30, 0,40,20,60}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        for (int zoom = 1; zoom <= 2; ++zoom)
            for (int scale = 1; scale <= 2; ++scale) check(&cases[i], zoom, scale);
    puts("flex basis and factor pixels passed");
    return 0;
}
