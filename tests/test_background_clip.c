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

typedef enum { GRADIENT_RIGHT, GRADIENT_BOTTOM, GRADIENT_HARD, GRADIENT_PIXELS,
               GRADIENT_ODD } gradient_kind;
static int scaled(int value, int zoom) { return (value * zoom + 50) / 100; }

/* Independent midpoint reference: red-to-blue interpolation rounds each
 * channel to the nearest integer. The image repeats from the padding box. */
static uint32_t gradient_color(gradient_kind kind, int x, int y, int scale,
                               int pad_x, int pad_y, int pad_w, int pad_h, int zoom) {
    int origin = (kind == GRADIENT_BOTTOM ? pad_y : pad_x) * scale;
    int size = (kind == GRADIENT_BOTTOM ? pad_h : pad_w) * scale;
    int sample = (kind == GRADIENT_BOTTOM ? y : x) - origin;
    sample %= size;
    if (sample < 0) sample += size;
    if (kind == GRADIENT_HARD)
        return 2 * sample + 1 >= size ? 0x0000ff : 0xff0000;
    /* Work in hundredths of a physical pixel: pixel stops are not rounded
     * to whole device pixels when zoom or scale yields a fractional edge. */
    int denominator = kind == GRADIENT_PIXELS ? 10 * zoom * scale : size * 100;
    int numerator = sample * 100 + 50;
    if (numerator > denominator) numerator = denominator;
    int blue = (255 * numerator + denominator / 2) / denominator;
    int red = (255 * (denominator - numerator) + denominator / 2) / denominator;
    return ((uint32_t)red << 16) | (uint32_t)blue;
}

static void gradient_case(gradient_kind kind, clip_kind clip, int zoom, int scale,
                          int scroll, int clipped) {
    static const char *const gradients[] = {
        "linear-gradient(to right,red,blue)", "linear-gradient(to bottom,red,blue)",
        "linear-gradient(to right,red 0%,red 50%,blue 50%,blue 100%)",
        "linear-gradient(to right,red 0px,blue 10px)", "linear-gradient(to right,red,blue)"};
    static const char *const clips[] = {"border-box", "padding-box", "content-box"};
    int content_w = kind == GRADIENT_HARD || kind == GRADIENT_ODD ? 21 : 20;
    char html[768];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:#204060}.box{width:%dpx;height:12px;margin:5px;"
        "padding:3px 4px 5px 6px;border:2px solid transparent;background-image:%s;"
        "background-clip:%s}</style><div class=box></div>", content_w, gradients[kind], clips[clip]);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = load(html);
    int width = scaled(48, zoom), canvas_w = width + 8, canvas_h = 60;
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    int stride = canvas_w * scale + 7, rows = canvas_h * scale;
    size_t count = (size_t)stride * rows;
    uint32_t *pixels = malloc(count * sizeof *pixels);
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = guard;
    struct desk_canvas canvas;
    struct desk_rect frame = {3, 2, width, 50};
    assert(!desk_canvas_init_scaled(&canvas, pixels, canvas_w, canvas_h, stride, scale));
    if (clipped) desk_clip(&canvas, (struct desk_rect){5, 6, width / 2, 23});
    struct desk_rect saved = canvas.clip;
    assert(!sb_srvrui_paint(view, &canvas, frame, scroll));
    assert(!memcmp(&saved, &canvas.clip, sizeof saved));
    int margin = scaled(5, zoom), border = scaled(2, zoom);
    int pl = scaled(6, zoom), pr = scaled(4, zoom), pt = scaled(3, zoom), pb = scaled(5, zoom);
    int cw = scaled(content_w, zoom), ch = scaled(12, zoom);
    int pad_x = margin + border, pad_y = margin + border;
    int pad_w = pl + cw + pr, pad_h = pt + ch + pb;
    int left = margin, top = margin, right = pad_x + pad_w + border, bottom = pad_y + pad_h + border;
    if (clip >= PADDING_BOX) { left = pad_x; top = pad_y; right -= border; bottom -= border; }
    if (clip == CONTENT_BOX) { left += pl; top += pt; right -= pr; bottom -= pb; }
    int colored = 0;
    for (int y = 0; y < rows; ++y) for (int x = 0; x < stride; ++x) {
        int lx = x / scale, ly = y / scale;
        int inside = x < canvas_w * scale && lx >= frame.x && lx < frame.x + frame.w &&
                     ly >= frame.y && ly < frame.y + frame.h;
        if (clipped) inside = inside && lx >= 5 && lx < 5 + width / 2 && ly >= 6 && ly < 29;
        uint32_t expected = guard;
        if (inside) {
            int dx = x - frame.x * scale, dy = y - frame.y * scale + scroll * scale;
            if (dx >= left * scale && dx < right * scale && dy >= top * scale && dy < bottom * scale) {
                expected = gradient_color(kind, dx, dy, scale, pad_x, pad_y, pad_w, pad_h, zoom);
                ++colored;
            } else expected = backdrop;
        }
        assert(pixels[(size_t)y * stride + x] == expected);
    }
    assert(colored);
    if (kind == GRADIENT_ODD && clip == BORDER_BOX && zoom == 100 && scale == 1 && !scroll && !clipped) {
        int x = frame.x + pad_x + pad_w / 2, y = frame.y + pad_y;
        assert(pixels[(size_t)y * stride + x] == 0x800080);
    }
    free(pixels);
    sb_view_destroy(view);
}

int main(void) {
    for (int clip = BORDER_BOX; clip <= CONTENT_BOX; ++clip) {
        pixels_case((clip_kind)clip, 12, 0, 1, 0, 0);
        pixels_case((clip_kind)clip, 0, 0, 1, 0, 0);
        pixels_case((clip_kind)clip, 0, 1, 1, 0, 0);
        pixels_case((clip_kind)clip, 12, 0, 2, 7, 1);
    }
    geometry_case();
    for (int kind = GRADIENT_RIGHT; kind <= GRADIENT_ODD; ++kind)
        for (int clip = BORDER_BOX; clip <= CONTENT_BOX; ++clip) {
            gradient_case((gradient_kind)kind, (clip_kind)clip, 100, 1, 0, 0);
            gradient_case((gradient_kind)kind, (clip_kind)clip, 100, 2, 7, 1);
            gradient_case((gradient_kind)kind, (clip_kind)clip, 150, 2, 5, 1);
        }
    gradient_case(GRADIENT_PIXELS, BORDER_BOX, 125, 1, 0, 0);
    gradient_case(GRADIENT_PIXELS, CONTENT_BOX, 125, 2, 5, 1);
    puts("background clip paint tests passed");
    return 0;
}
