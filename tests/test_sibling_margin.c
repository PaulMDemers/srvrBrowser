#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name, *first, *second, *child, *between;
    int target_y, separator_y;
} scenario;

static const scenario cases[] = {
    {"positive", "margin-bottom:20px", "margin-top:30px", "", "", 80, -1},
    {"negative", "margin-bottom:20px", "margin-top:-7px", "", "", 63, -1},
    {"both-negative", "margin-bottom:-7px", "margin-top:-13px", "", "", 37, -1},
    {"negative-prev", "margin-bottom:-15px", "margin-top:20px", "", "", 55, -1},
    {"nested-mixed", "margin-bottom:10px", "margin-top:20px", "margin-top:-15px", "nested", 55, -1},
    {"nested-negative", "margin-bottom:-12px", "margin-top:20px", "margin-top:-15px", "nested", 55, -1},
    {"nested-positive", "margin-bottom:25px", "margin-top:20px", "margin-top:-15px", "nested", 60, -1},
    {"separated", "margin-bottom:20px", "margin-top:30px", "", "<div style='height:2px;background:black'></div>", 102, 70},
    {"absolute", "margin-bottom:20px", "margin-top:30px", "", "<div style='position:absolute;top:0'></div>", 80, -1},
    {"empty", "margin-bottom:20px", "margin-top:30px", "", "<div style='margin-top:40px;margin-bottom:-10px'></div>", 80, -1},
    {"empty-chain", "margin-bottom:20px", "margin-top:30px", "", "<div style='margin-top:40px;margin-bottom:-10px'></div><div style='margin-top:-25px;margin-bottom:5px'></div>", 65, -1},
    {"whitespace", "margin-bottom:20px", "margin-top:30px", "", " \n ", 80, -1},
    {"flow-root", "margin-bottom:20px", "margin-top:30px", "display:flow-root", "", 80, -1},
};

static void check(const scenario *c, int zoom, int density) {
    char html[2048], target[512];
    if (!strcmp(c->between, "nested"))
        snprintf(target, sizeof target, "<div style='%s;padding-bottom:1px'><a href=two style='%s;display:block;width:40px;height:10px;background:blue'></a></div>", c->second, c->child);
    else
        snprintf(target, sizeof target, "%s<a href=two style='display:block;width:40px;height:10px;background:blue;%s;%s'></a>", c->between, c->second, c->child);
    int length = snprintf(html, sizeof html, "<style>body{margin:0;background:white}main{padding-top:40px;width:100px}</style><main><a href=one style='display:block;width:40px;height:10px;background:red;%s'></a>%s</main>", c->first, target);
    assert(length > 0 && (size_t)length < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)length));
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, 120 * zoom));
    int width = 120 * zoom, height = 120 * zoom, stride = width * density;
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    struct desk_canvas canvas;
    assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, canvas.clip, 0));
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
        int yy = y / zoom, xx = x / zoom;
        uint32_t expected = 0xffffff;
        const char *href = NULL;
        if (xx < 40 && yy >= 40 && yy < 50) { expected = 0xff0000; href = "one"; }
        if (c->separator_y >= 0 && xx < 100 && yy >= c->separator_y && yy < c->separator_y + 2) {
            expected = 0x000000; href = NULL;
        }
        if (xx < 40 && yy >= c->target_y && yy < c->target_y + 10) { expected = 0x0000ff; href = "two"; }
        for (int dy = 0; dy < density; ++dy) for (int dx = 0; dx < density; ++dx) {
            uint32_t actual = pixels[(size_t)(y * density + dy) * stride + x * density + dx];
            if (actual != expected) fprintf(stderr, "%s zoom=%d density=%d x=%d y=%d got=%06x expected=%06x\n", c->name, zoom, density, x, y, actual, expected);
            assert(actual == expected);
        }
        size_t hit = sb_view_link_at(view, x, y);
        if ((href && (!hit || strcmp(sb_view_link_href(view, hit), href))) || (!href && hit))
            fprintf(stderr, "%s zoom=%d density=%d x=%d y=%d expected hit=%s actual=%s\n",
                    c->name, zoom, density, x, y, href ? href : "none", hit ? sb_view_link_href(view, hit) : "none");
        if (href) assert(hit && !strcmp(sb_view_link_href(view, hit), href));
        else assert(!hit);
    }
    free(pixels);
    sb_view_destroy(view);
}

static void clipped(int zoom, int density) {
    const char html[] = "<style>body{margin:0;background:white}"
        "main{padding-top:40px;width:100px;height:8px;overflow:hidden}"
        "a{display:block;width:40px;height:10px}"
        "#first{background:red;margin-bottom:-7px}"
        "#second{background:blue;margin-top:-13px}</style>"
        "<main><a id=first href=one></a><a id=second href=two></a></main>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)));
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, 120 * zoom));
    int width = 120 * zoom, height = 100 * zoom, stride = width * density;
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    struct desk_canvas canvas;
    assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, canvas.clip, 0));
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
        int yy = y / zoom, xx = x / zoom;
        bool blue = xx < 40 && yy >= 37 && yy < 47;
        bool red = xx < 40 && yy == 47;
        uint32_t expected = blue ? 0x0000ff : red ? 0xff0000 : 0xffffff;
        for (int dy = 0; dy < density; ++dy) for (int dx = 0; dx < density; ++dx)
            assert(pixels[(size_t)(y * density + dy) * stride + x * density + dx] == expected);
        size_t hit = sb_view_link_at(view, x, y);
        if (blue || red) assert(hit && !strcmp(sb_view_link_href(view, hit), blue ? "two" : "one"));
        else assert(!hit);
    }
    free(pixels);
    sb_view_destroy(view);
}

int main(void) {
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        for (int zoom = 1; zoom <= 2; ++zoom)
            for (int density = 1; density <= 2; ++density)
                check(&cases[i], zoom, density);
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int density = 1; density <= 2; ++density)
            clipped(zoom, density);
    puts("sibling margin collapse paint and hits passed");
    return 0;
}
