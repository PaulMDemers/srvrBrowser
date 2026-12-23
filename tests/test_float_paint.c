#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Margin boxes: A occupies (0,0)-(24,24), B (24,0)-(64,30),
 * C (80,0)-(100,40). D cannot fit until y=30, and E clears both at y=40. */
static void painted_floats(void) {
    const char *html = "<style>body{margin:0;background:white}.box{width:100px;height:55px;"
                       "background:#eeeeee}a{display:block}"
                       "#a{float:left;width:20px;height:20px;margin:2px;background:#aa0000}"
                       "#b{float:left;width:40px;height:30px;background:#00aa00}"
                       "#c{float:right;width:20px;height:40px;background:#0000aa}"
                       "#d{float:left;width:40px;height:10px;background:#aaaa00}"
                       "#e{clear:both;width:30px;height:10px;background:#aa00aa}</style>"
                       "<div class=box><a id=a href=one></a><a id=b href=two></a>"
                       "<a id=c href=three></a><a id=d href=four></a><a id=e href=five></a></div>";
    static const int boxes[][4] = {{2,2,20,20}, {24,0,40,30}, {80,0,20,40},
                                   {0,30,40,10}, {0,40,30,10}};
    static const uint32_t colors[] = {0xaa0000,0x00aa00,0x0000aa,0xaaaa00,0xaa00aa};
    static const char *const hrefs[] = {"one","two","three","four","five"};
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    for (int zoom = 1; zoom <= 2; ++zoom) {
        int width = 110 * zoom, height = 65 * zoom, scroll = 3 * zoom;
        assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, width));
        for (int scale = 1; scale <= 2; ++scale) {
            int stride = width * scale + 3;
            size_t count = (size_t)stride * height * scale;
            uint32_t *pixels = malloc(count * sizeof(*pixels));
            assert(pixels);
            for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
            struct desk_canvas canvas;
            struct desk_rect clip = {2 * zoom, 2 * zoom, 104 * zoom, 58 * zoom};
            assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
            desk_clip(&canvas, clip);
            struct desk_rect saved = canvas.clip;
            assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,width,height}, scroll));
            assert(!memcmp(&saved, &canvas.clip, sizeof saved));
            for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
                int lx = x / scale, ly = y / scale, dx = lx / zoom, dy = (ly + scroll) / zoom;
                int inside = x < width * scale && lx >= clip.x && lx < clip.x + clip.w &&
                             ly >= clip.y && ly < clip.y + clip.h;
                uint32_t expected = 0xaaaaaaaa;
                const char *href = NULL;
                if (inside) {
                    expected = dx < 100 && dy < 55 ? 0xeeeeee : 0xffffff;
                    for (int i = 0; i < 5; ++i)
                        if (dx >= boxes[i][0] && dx < boxes[i][0] + boxes[i][2] &&
                            dy >= boxes[i][1] && dy < boxes[i][1] + boxes[i][3]) {
                            expected = colors[i]; href = hrefs[i];
                        }
                }
                assert(pixels[(size_t)y * stride + x] == expected);
                if (inside && x % scale == 0 && y % scale == 0) {
                    size_t hit = sb_view_link_at(v, lx, ly + scroll);
                    if (href) assert(hit && !strcmp(sb_view_link_href(v, hit), href));
                    else assert(!hit);
                }
            }
            free(pixels);
        }
    }
    sb_view_destroy(v);
}
int main(void) {
    painted_floats();
    puts("float paint checks passed");
    return 0;
}
