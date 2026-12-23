#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <srvr_browser/srvrui.h>

enum { WIDTH = 56, HEIGHT = 50 };
static const uint32_t guard = 0xaaaaaaaa, backdrop = 0x204060, fill = 0xff0000;

typedef enum { BORDER_BOX, PADDING_BOX, CONTENT_BOX } clip_kind;

static sb_view *load(const char *html) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 48));
    return view;
}

/* The border box begins at (5,5). Padding is top/right/bottom/left
 * 3/4/5/6, and all four transparent borders are 2px. */
static void pixels_case(clip_kind clip, int height, int flex, int scale, int scroll, int clipped) {
    const char *clips[] = {"", "background-clip:padding-box;", "background-clip:content-box;"};
    char html[1024];
    int written;
    if (flex) {
        written = snprintf(html, sizeof html,
            "<style>body{margin:0;background-color:#204060}"
            ".row{display:flex;width:40px;height:30px;margin:5px}"
            ".box{flex:1;box-sizing:border-box;padding:3px 4px 5px 6px;"
            "border:2px solid transparent;background-color:#ff0000;%s}</style>"
            "<div class=row><div class=box></div></div>", clips[clip]);
    } else {
        written = snprintf(html, sizeof html,
            "<style>body{margin:0;background-color:#204060}"
            ".box{width:20px;height:%dpx;margin:5px;padding:3px 4px 5px 6px;"
            "border:2px solid transparent;background-color:#ff0000;%s}</style>"
            "<div class=box></div>", height, clips[clip]);
    }
    assert(written > 0 && (size_t)written < sizeof html);
    sb_view *view = load(html);
    int stride = WIDTH * scale + 7, rows = HEIGHT * scale;
    size_t count = (size_t)stride * rows;
    uint32_t *pixels = malloc(count * sizeof *pixels);
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = guard;
    struct desk_canvas canvas;
    struct desk_rect frame = {3, 2, 48, 40};
    assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH, HEIGHT, stride, scale));
    if (clipped) desk_clip(&canvas, (struct desk_rect){5, 6, 25, 20});
    struct desk_rect saved = canvas.clip;
    assert(!sb_srvrui_paint(view, &canvas, frame, scroll));
    assert(!memcmp(&saved, &canvas.clip, sizeof saved));

    int right = flex ? 45 : 39, bottom = flex ? 35 : 17 + height;
    int left = 5, top = 5;
    if (clip >= PADDING_BOX) { left += 2; top += 2; right -= 2; bottom -= 2; }
    if (clip == CONTENT_BOX) { left += 6; top += 3; right -= 4; bottom -= 5; }
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < stride; ++x) {
            int lx = x / scale, ly = y / scale;
            int inside = x < WIDTH * scale && lx >= frame.x && lx < frame.x + frame.w &&
                         ly >= frame.y && ly < frame.y + frame.h;
            if (clipped) inside = inside && lx >= 5 && lx < 30 && ly >= 6 && ly < 26;
            uint32_t expected = guard;
            if (inside) {
                int dx = lx - frame.x, dy = ly - frame.y + scroll;
                expected = dx >= left && dx < right && dy >= top && dy < bottom ? fill : backdrop;
            }
            assert(pixels[(size_t)y * stride + x] == expected);
        }
    }
    free(pixels);
    sb_view_destroy(view);
}

/* A clip changes neither document flow nor the hit box of the next control. */
static void geometry_case(void) {
    const char *clips[] = {"border-box", "padding-box", "content-box"};
    int initial_height = -1, bx = 0, by = 0, bw = 0, bh = 0;
    for (size_t i = 0; i < 3; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html,
            "<style>body{margin:0}.box{height:12px;margin:5px;"
            "padding:3px 4px 5px 6px;border:2px solid transparent;"
            "background-color:red;background-clip:%s}</style>"
            "<div class=box></div><input id=check type=checkbox>", clips[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = load(html);
        size_t target = sb_view_focus_next(view, 0);
        assert(target && !strcmp(sb_view_element_id(view, target), "check"));
        int x, y, w, h;
        assert(!sb_view_control_box(view, target, &x, &y, &w, &h));
        assert(w > 0 && h > 0 && sb_view_target_at(view, x + w / 2, y + h / 2) == target);
        if (!i) { initial_height = sb_view_height(view); bx = x; by = y; bw = w; bh = h; }
        else assert(sb_view_height(view) == initial_height && x == bx && y == by && w == bw && h == bh);
        sb_view_destroy(view);
    }
}

int main(void) {
    for (int clip = BORDER_BOX; clip <= CONTENT_BOX; ++clip) {
        pixels_case((clip_kind)clip, 12, 0, 1, 0, 0);
        pixels_case((clip_kind)clip, 0, 0, 1, 0, 0);
        pixels_case((clip_kind)clip, 0, 1, 1, 0, 0);
        pixels_case((clip_kind)clip, 12, 0, 2, 7, 1);
    }
    geometry_case();
    puts("background clip paint tests passed");
    return 0;
}
