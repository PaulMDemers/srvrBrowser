#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static const sb_command *run(const sb_view *v, const char *word) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && !strcmp(c->text, word)) return c;
    }
    assert(0);
    return NULL;
}

static void overlap(sb_view *v, unsigned scale) {
    enum { WIDTH = 185, HEIGHT = 120, PITCH = 189 };
    const struct desk_rect frame = {3, 7, 160, 100};
    int stride = PITCH * (int)scale, rows = HEIGHT * (int)scale;
    size_t bytes = (size_t)stride * rows * sizeof(uint32_t);
    uint32_t *pixels = malloc(bytes), *tiles = malloc(bytes);
    struct desk_canvas a, b;
    assert(pixels && tiles);
    memset(pixels, 0x77, bytes);
    memset(tiles, 0x77, bytes);
    assert(!desk_canvas_init_scaled(&a, pixels, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&b, tiles, WIDTH, HEIGHT, stride, scale));
    assert(!sb_srvrui_paint(v, &a, frame, 5));
    for (int y = 0; y < HEIGHT; y += 9)
        for (int x = 0; x < WIDTH; x += 13) {
            desk_clip(&b, (struct desk_rect){x, y, 13, 9});
            assert(!sb_srvrui_paint(v, &b, frame, 5));
        }
    assert(!memcmp(pixels, tiles, bytes));
    /* The raised box starts at (12,15) in document coordinates. Its
     * positive child is above a later sibling. The negative one is behind. */
    struct { int x, y; uint32_t rgb; const char *href; } samples[] = {
        {11, 14, 0xffffff, NULL}, {13, 16, 0x117799, "base"},
        {24, 26, 0xbb6633, "front"}, {55, 52, 0xbb6633, "front"},
        {97, 35, 0x334455, NULL}, {119, 50, 0x117799, "base"},
        {135, 50, 0xffffff, NULL}
    };
    for (size_t i = 0; i < sizeof(samples) / sizeof(*samples); ++i) {
        int x = samples[i].x, y = samples[i].y;
        size_t pos = (size_t)(frame.y + y - 5) * scale * stride + (frame.x + x) * scale;
        assert(pixels[pos] == samples[i].rgb);
        size_t hit = sb_srvrui_link_at(v, frame, 5, frame.x + x, frame.y + y - 5);
        if (samples[i].href) assert(hit && !strcmp(sb_view_link_href(v, hit), samples[i].href));
        else assert(!hit);
    }
    free(tiles);
    free(pixels);
}

int main(void) {
    const char *html =
        "<style>"
        "figure{position:relative;top:5px;left:2px;width:120px;margin:10px;height:70px;overflow:clip}"
        ".front{position:absolute;top:10px;left:10px;z-index:3;background-color:#bb6633;"
        "padding:4px;width:56px;height:30px}"
        ".middle{position:absolute;top:15px;left:20px;z-index:1;background-color:#334455;"
        "width:80px;height:28px}"
        ".behind{position:absolute;top:-3px;left:-5px;z-index:-1;background-color:#eecc11;height:40px}"
        ".base{display:block;height:70px;background-color:#117799}"
        "</style><figure id='panel'>"
        "<a href='front' class='front'>High</a><div class='middle'>Low</div>"
        "<div class='behind'>Rear</div><a href='base' class='base'>Base</a>"
        "</figure><p>Tail</p>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    assert(v->layout.paint_order && sb_view_fragment_y(v, "#panel") == 15);
    assert(!strcmp(sb_view_text(v), "High\nLow\nRear\nBase\nTail"));
    const sb_command *high = run(v, "High");
    assert(high->x == 26 && high->y == 29 && run(v, "Tail")->y == 90);
    assert(sb_view_caret_at(v, 33, 31) < 5);
    overlap(v, 1);
    overlap(v, 2);
    assert(sb_view_focus_next(v, 0) == high->link);
    assert(sb_view_focus_next(v, 0) == run(v, "Base")->link);
    assert(sb_view_find(v, "High\nLow", 0) && sb_view_selection_y(v) == 29);
    assert(!sb_view_set_zoom(v, 150));
    assert(sb_view_fragment_y(v, "#panel") == 23 && sb_view_selection_y(v) == 44);
    assert(run(v, "Tail")->y == 135 && v->parses == 1);
    size_t *order = v->layout.paint_order;
    size_t original_limit = v->limits.memory_bytes;
    v->limits.memory_bytes = v->used;
    assert(sb_view_layout(v, 210) == -1 && *sb_view_error(v));
    assert(order == v->layout.paint_order && sb_view_selection_y(v) == 44);
    v->limits.memory_bytes = original_limit;
    assert(!sb_view_load_html(v, "Plain", 5));
    assert(!v->layout.layers && !v->layout.paint_order);
    sb_view_destroy(v);
    puts("Positioned paint and interaction checks passed");
    return 0;
}
