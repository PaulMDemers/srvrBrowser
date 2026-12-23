#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void distribution_checks(void) {
    static const char *const mode[] = {"start", "end", "center", "space-between", "space-around", "space-evenly"};
    static const int left[][3] = {{3,18,33}, {63,78,93}, {33,48,63},
                                  {3,48,93}, {13,48,83}, {18,48,78}};
    static const uint32_t colors[] = {0xaa0000, 0x00aa00, 0x0000aa};
    static const char *const hrefs[] = {"one", "two", "three"};
    enum { WIDTH = 110, HEIGHT = 20 };
    for (int grid = 0; grid < 2; ++grid) for (size_t m = 0; m < 6; ++m) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<style>body{background:white}main{display:%s;width:100px;height:10px;padding:3px;"
            "gap:5px;justify-content:%s;background:#eeeeee;%s}"
            "a{display:block;width:10px;height:10px}#a{background:#aa0000}"
            "#b{background:#00aa00}#c{background:#0000aa}</style>"
            "<main><a id=a href=one></a><a id=b href=two></a><a id=c href=three></a></main>",
            grid ? "grid" : "flex", mode[m], grid ? "grid-template-columns:10px 10px 10px" : "");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = sb_srvrui_create(NULL);
        assert(v && !sb_view_load_html(v, html, (size_t)n) && !sb_view_layout(v, WIDTH));
        for (int scale = 1; scale <= 2; ++scale) {
            int stride = WIDTH * scale;
            uint32_t *pixels = calloc((size_t)stride * HEIGHT * scale, sizeof(*pixels));
            struct desk_canvas canvas;
            assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, WIDTH, HEIGHT, stride, scale));
            assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
            for (int y = 0; y < HEIGHT; ++y) for (int x = 0; x < WIDTH; ++x) {
                uint32_t color = x < 106 && y < 16 ? 0xeeeeee : 0xffffff;
                const char *href = NULL;
                for (int i = 0; i < 3; ++i)
                    if (x >= left[m][i] && x < left[m][i] + 10 && y >= 3 && y < 13) {
                        color = colors[i]; href = hrefs[i];
                    }
                for (int dy = 0; dy < scale; ++dy) for (int dx = 0; dx < scale; ++dx)
                    assert(pixels[(y * scale + dy) * stride + x * scale + dx] == color);
                size_t hit = sb_view_link_at(v, x, y);
                if (href) assert(hit && !strcmp(sb_view_link_href(v, hit), href));
                else assert(!hit);
            }
            free(pixels);
        }
        sb_view_destroy(v);
    }
}

static void column_pixels(void) {
    static const uint32_t colors[] = {0xaa0000, 0x00aa00, 0x0000aa};
    static const char *const hrefs[] = {"one", "two", "three"};
    for (int reverse = 0; reverse < 2; ++reverse) {
        char html[768];
        int n = snprintf(html, sizeof html,
            "<style>body{background:white}main{display:flex;flex-direction:%s;width:40px;height:90px;"
            "padding:3px;gap:5px;justify-content:space-between;background:#eeeeee}"
            "a{display:block;height:20px}#a{background:#aa0000}#b{background:#00aa00}"
            "#c{background:#0000aa}</style><main><a id=a href=one></a>"
            "<a id=b href=two></a><a id=c href=three></a></main>",
            reverse ? "column-reverse" : "column");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = sb_srvrui_create(NULL);
        assert(v && !sb_view_load_html(v, html, (size_t)n));
        for (int zoom = 1; zoom <= 2; ++zoom) {
            int width = 50 * zoom, height = 100 * zoom, scroll = 4 * zoom;
            assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, width));
            for (int scale = 1; scale <= 2; ++scale) {
                int stride = width * scale;
                uint32_t *pixels = calloc((size_t)stride * height * scale, sizeof(*pixels));
                struct desk_canvas canvas;
                assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
                assert(!sb_srvrui_paint(v, &canvas, canvas.clip, scroll));
                for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
                    int dx = x / zoom, dy = (y + scroll) / zoom;
                    uint32_t color = dx < 46 && dy < 96 ? 0xeeeeee : 0xffffff;
                    const char *href = NULL;
                    for (int i = 0; i < 3; ++i) {
                        int top = 3 + (reverse ? 2 - i : i) * 35;
                        if (dx >= 3 && dx < 43 && dy >= top && dy < top + 20) {
                            color = colors[i]; href = hrefs[i];
                        }
                    }
                    for (int sy = 0; sy < scale; ++sy) for (int sx = 0; sx < scale; ++sx)
                        assert(pixels[(y * scale + sy) * stride + x * scale + sx] == color);
                    size_t hit = sb_view_link_at(v, x, y + scroll);
                    if (href) assert(hit && !strcmp(sb_view_link_href(v, hit), href));
                    else assert(!hit);
                }
                free(pixels);
            }
        }
        sb_view_destroy(v);
    }
}

static void reverse_wrap_pixels(void) {
    static const uint32_t colors[] = {0xaa0000, 0x00aa00, 0x0000aa, 0xaaaa00};
    static const char *const hrefs[] = {"one", "two", "three", "four"};
    for (int reverse = 0; reverse < 2; ++reverse) for (int cross_reverse = 0; cross_reverse < 2; ++cross_reverse) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<style>body{background:white}main{display:flex;width:55px;height:93px;padding:3px;gap:5px;"
            "background:#eeeeee;flex-direction:%s;flex-wrap:%s;align-content:space-between}"
            "a{display:block;width:20px;height:20px}#a{background:#aa0000}#b{background:#00aa00}"
            "#c{background:#0000aa}#d{background:#aaaa00}</style>"
            "<main><a id=a href=one></a><a id=b href=two></a>"
            "<a id=c href=three></a><a id=d href=four></a></main>",
            reverse ? "row-reverse" : "row", cross_reverse ? "wrap-reverse" : "wrap");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = sb_srvrui_create(NULL);
        assert(v && !sb_view_load_html(v, html, (size_t)n));
        for (int zoom = 1; zoom <= 2; ++zoom) {
            int width = 70 * zoom, height = 105 * zoom, scroll = 4 * zoom;
            assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, width));
            for (int scale = 1; scale <= 2; ++scale) {
                int stride = width * scale;
                uint32_t *pixels = calloc((size_t)stride * height * scale, sizeof(*pixels));
                struct desk_canvas canvas;
                assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
                assert(!sb_srvrui_paint(v, &canvas, canvas.clip, scroll));
                for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
                    int dx = x / zoom, dy = (y + scroll) / zoom;
                    uint32_t color = dx < 61 && dy < 99 ? 0xeeeeee : 0xffffff;
                    const char *href = NULL;
                    for (int i = 0; i < 4; ++i) {
                        int left = 3 + (reverse ? (i % 2 ? 10 : 35) : (i % 2 ? 25 : 0));
                        int top = 3 + ((i / 2 == cross_reverse) ? 0 : 73);
                        if (dx >= left && dx < left + 20 && dy >= top && dy < top + 20) {
                            color = colors[i]; href = hrefs[i];
                        }
                    }
                    for (int sy = 0; sy < scale; ++sy) for (int sx = 0; sx < scale; ++sx)
                        assert(pixels[(y * scale + sy) * stride + x * scale + sx] == color);
                    size_t hit = sb_view_link_at(v, x, y + scroll);
                    if (href) assert(hit && !strcmp(sb_view_link_href(v, hit), href));
                    else assert(!hit);
                }
                free(pixels);
            }
        }
        sb_view_destroy(v);
    }
}

static void cross_alignment_pixels(void) {
    static const uint32_t colors[] = {0xaa0000, 0x00aa00, 0x0000aa, 0xaaaa00};
    static const char *const hrefs[] = {"one", "two", "three", "four"};
    static const int y_positions[] = {34, 64, 64, 34};
    for (int grid = 0; grid < 2; ++grid) {
        char html[1200];
        int n = snprintf(html, sizeof html,
            "<style>body{background:white}main{display:%s;width:80px;height:80px;padding:4px;"
            "align-items:center;background:#eeeeee;%s}a{display:block;width:10px;height:20px}"
            "#a{background:#aa0000}#b{background:#00aa00;align-self:end}"
            "#c{background:#0000aa;align-self:start;margin-top:auto}"
            "#d{background:#aaaa00;align-self:end;margin-top:auto;margin-bottom:auto}</style>"
            "<main><a id=a href=one></a><a id=b href=two></a>"
            "<a id=c href=three></a><a id=d href=four></a></main>",
            grid ? "grid" : "flex",
            grid ? "grid-template-columns:10px 10px 10px 10px;grid-template-rows:80px" : "");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = sb_srvrui_create(NULL);
        assert(v && !sb_view_load_html(v, html, (size_t)n));
        for (int zoom = 1; zoom <= 2; ++zoom) {
            int width = 100 * zoom, height = 95 * zoom, scroll = 7 * zoom;
            assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, width));
            for (int scale = 1; scale <= 2; ++scale) {
                int stride = width * scale + 5;
                size_t count = (size_t)stride * height * scale;
                uint32_t *pixels = malloc(count * sizeof(*pixels));
                assert(pixels);
                for (size_t p = 0; p < count; ++p) pixels[p] = 0xaaaaaaaa;
                struct desk_canvas canvas;
                struct desk_rect clip = {3 * zoom, 5 * zoom, 70 * zoom, 75 * zoom};
                assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
                desk_clip(&canvas, clip);
                struct desk_rect saved = canvas.clip;
                assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, width, height}, scroll));
                assert(!memcmp(&saved, &canvas.clip, sizeof saved));
                for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
                    int lx = x / scale, ly = y / scale, dx = lx / zoom, dy = (ly + scroll) / zoom;
                    int inside = x < width * scale && lx >= clip.x && lx < clip.x + clip.w &&
                                 ly >= clip.y && ly < clip.y + clip.h;
                    uint32_t expected = 0xaaaaaaaa;
                    const char *href = NULL;
                    if (inside) {
                        expected = dx < 88 && dy < 88 ? 0xeeeeee : 0xffffff;
                        for (int i = 0; i < 4; ++i)
                            if (dx >= 4 + i * 10 && dx < 14 + i * 10 &&
                                dy >= y_positions[i] && dy < y_positions[i] + 20) {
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
}

/* A 145px content box loses 9px to the gap and 4px to the right border.
 * The remaining 132px splits into 88px and 44px. The first column holds
 * a shorter row with two 42px links and a 4px gap of its own. */
static const char page[] =
    "<style>body{padding:3px;background-color:#f0ead6}"
    "main{display:flex;gap:9px;padding:2px;border:1px solid #122145;"
    "height:90px;max-height:72px;box-sizing:border-box;background-color:#ddddee}"
    "section{flex:2;background-color:#dafaed} nav{display:flex;column-gap:4px}"
    "a{flex:1} #first{height:30px;background-color:#eb7128}"
    "#second{background-color:#278066}"
    "#third{border:2px solid #921054;background-color:#ffdd88}</style>"
    "<main><section><nav><a href='one' id=first></a><a href='two' id=second></a></nav>"
    "</section><a href='three' id=third></a></main>";

static uint32_t expected(int x, int y, const char **href) {
    *href = NULL;
    if (x < 3 || x >= 154 || y < 3 || y >= 75) return 0xf0ead6;
    if (x == 3 || x == 153 || y == 3 || y == 74) return 0x122145;
    if (x < 6 || x >= 151 || y < 6 || y >= 72 || (x >= 94 && x < 103)) return 0xddddee;
    if (x >= 103) {
        *href = "three";
        return x < 105 || x >= 149 || y < 8 || y >= 70 ? 0x921054 : 0xffdd88;
    }
    if (y >= 36 || (x >= 48 && x < 52)) return 0xdafaed;
    *href = x < 48 ? "one" : "two";
    return x < 48 ? 0xeb7128 : 0x278066;
}

static void check(sb_view *view, int zoom, int scale) {
    const int width = 157 * zoom, height = 86 * zoom, scroll = 5 * zoom;
    const int stride = width * scale, rows = height * scale;
    struct desk_canvas canvas;
    struct desk_rect frame = {0, 0, width, height};
    uint32_t *pixels = calloc((size_t)stride * rows, sizeof(*pixels));
    assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    assert(sb_view_height(view) == 78 * zoom);
    for (int y = 0; y < height; y += 17) {
        desk_clip(&canvas, (struct desk_rect){0, y, width, 17});
        assert(!sb_srvrui_paint(view, &canvas, frame, scroll));
    }
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < stride; ++x) {
            const char *href;
            uint32_t color = expected(x / scale / zoom, (y / scale + scroll) / zoom, &href);
            assert(pixels[y * stride + x] == color);
            if (x % scale || y % scale) continue;
            size_t hit = sb_srvrui_link_at(view, frame, scroll, x / scale, y / scale);
            if (href) assert(hit && !strcmp(sb_view_link_href(view, hit), href));
            else assert(!hit);
        }
    }
    free(pixels);
}

int main(void) {
    distribution_checks();
    column_pixels();
    reverse_wrap_pixels();
    cross_alignment_pixels();
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, sizeof(page) - 1));
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, zoom, scale);
    sb_view_destroy(view);
    return 0;
}
