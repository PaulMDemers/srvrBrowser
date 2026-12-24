#include "core/internal.h"
#include <srvr_browser/srvrui.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 2x2, bottom-up, padded 24-bit BGR: red/green above blue/white. */
static const unsigned char bmp[] = {
    'B', 'M', 70, 0, 0,  0, 0,   0, 0, 0,   54,  0,   0, 0, 40, 0, 0,   0, 2,   0, 0, 0, 2, 0,
    0,   0,   1,  0, 24, 0, 0,   0, 0, 0,   16,  0,   0, 0, 0,  0, 0,   0, 0,   0, 0, 0, 0, 0,
    0,   0,   0,  0, 0,  0, 255, 0, 0, 255, 255, 255, 0, 0, 0,  0, 255, 0, 255, 0, 0, 0};
static size_t image_node(const sb_view *v) {
    size_t i;
    for (i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].tag, "img"))
            return i;
    assert(0);
    return 0;
}
static void check_decode(void) {
    sb_view *v = sb_srvrui_create(NULL);
    sb_node node = {0};
    unsigned char bad[sizeof bmp];
    assert(v);
    v->doc.arena.view = v;
    assert(sb_decode_bmp(&v->doc, &node, bmp, sizeof bmp - 1) == -1);
    memcpy(bad, bmp, sizeof bad);
    bad[28] = 32;
    assert(sb_decode_bmp(&v->doc, &node, bad, sizeof bad) == -1 && !node.pixels);
    memcpy(bad, bmp, sizeof bad);
    bad[30] = 1;
    assert(sb_decode_bmp(&v->doc, &node, bad, sizeof bad) == -1);
    memcpy(bad, bmp, sizeof bad);
    bad[18] = 0xff;
    bad[19] = bad[20] = bad[21] = 0x7f;
    assert(sb_decode_bmp(&v->doc, &node, bad, sizeof bad) == -1);
    assert(sb_decode_bmp(&v->doc, &node, bmp, sizeof bmp) == 0);
    assert(node.image_width == 2 && node.image_height == 2);
    assert(node.pixels[0] == 0xff0000 && node.pixels[1] == 0x00ff00 && node.pixels[2] == 0x0000ff &&
           node.pixels[3] == 0xffffff);
    memcpy(bad, bmp, sizeof bad);
    bad[22] = 0xfe;
    bad[23] = bad[24] = bad[25] = 0xff;
    assert(sb_decode_bmp(&v->doc, &node, bad, sizeof bad) == 0);
    assert(node.pixels[0] == 0x0000ff && node.pixels[2] == 0xff0000);
    sb_view_destroy(v);
    {
        sb_limits limits = sb_default_limits();
        sb_node small = {0};
        limits.memory_bytes = sizeof(sb_view);
        v = sb_srvrui_create(&limits);
        assert(v);
        v->doc.arena.view = v;
        assert(sb_decode_bmp(&v->doc, &small, bmp, sizeof bmp) == -1);
        assert(!small.pixels && *sb_view_error(v));
        sb_view_destroy(v);
    }
}
/* Inline images emit a separate set of rectangles from block images. Both
 * must composite exactly once over the blue padding, including corners. */
static void check_border(unsigned scale, const char *display, sb_background_clip clip) {
    static const char *clips[] = {"border-box", "padding-box", "content-box"};
    char html[256];
    int length = snprintf(html, sizeof html,
        "<style>body{background:green}img{display:%s;background:blue;"
        "border:2px solid #ff000080;padding:1px;background-clip:%s}</style><img src=x>",
        display, clips[clip]);
    assert(length > 0 && (size_t)length < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)length));
    sb_node *img = &v->doc.nodes[image_node(v)];
    assert(!sb_decode_bmp(&v->doc, img, bmp, sizeof bmp));
    assert(!sb_view_layout(v, 24));
    int x0 = -1, y0 = -1;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *cmd = &v->layout.commands[i];
        if (cmd->op == SB_IMAGE) {
            x0 = cmd->x - 3;
            y0 = cmd->y - 3;
        }
    }
    assert(x0 == 0 && y0 >= 0 && y0 + 8 <= 32);
    uint32_t pixels[51 * 64];
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, 24, 32, 51, scale));
    assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
    for (unsigned y = 0; y < 8 * scale; ++y) {
        for (unsigned x = 0; x < 9 * scale; ++x) {
            unsigned i = x / scale, j = y / scale;
            uint32_t expected;
            if (i == 8) expected = 0x008000;
            else if (i < 2 || j < 2 || i >= 6 || j >= 6)
                expected = clip == SB_BACKGROUND_BORDER ? 0x80007f : 0x804000;
            else if (i == 2 || j == 2 || i == 5 || j == 5)
                expected = clip == SB_BACKGROUND_CONTENT ? 0x008000 : 0x0000ff;
            else expected = img->pixels[(j - 3) * 2 + i - 3];
            assert(pixels[(y0 * scale + y) * 51 + x] == expected);
        }
    }
    sb_view_destroy(v);
}
static void check_page(void) {
    const char *html = "<a href='next'><img src='x.bmp' alt='fallback'></a>";
    sb_view *v = sb_srvrui_create(NULL);
    size_t img, i, link = 0;
    int y = -1;
    uint32_t *pixels = malloc(44 * 60 * sizeof *pixels);
    struct desk_canvas canvas;
    assert(v && pixels && sb_view_load_html(v, html, strlen(html)) == 0);
    assert(sb_view_layout(v, 20) == 0);
    img = image_node(v);
    for (i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_TEXT && !strcmp(v->layout.commands[i].text, "fallback"))
            break;
    assert(i < v->layout.count);
    assert(sb_decode_bmp(&v->doc, &v->doc.nodes[img], bmp, sizeof bmp) == 0);
    assert(sb_view_layout(v, 21) == 0);
    for (i = 0; i < v->layout.count; ++i) {
        sb_command *c = &v->layout.commands[i];
        if (c->op == SB_IMAGE) {
            assert(c->w == 2 && c->h == 2);
            y = c->y;
            link = c->link;
            break;
        }
    }
    assert(y >= 0 && link && sb_view_link_at(v, 0, y) == link);
    assert(sb_view_link_y(v, link) == y);
    for (i = 0; i < 44 * 60; ++i)
        pixels[i] = 0x778899;
    assert(desk_canvas_init_scaled(&canvas, pixels, 21, 30, 44, 2) == 0);
    desk_clip(&canvas, (struct desk_rect){1, y, 1, 2});
    assert(sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, 21, 30}, 0) == 0);
    assert(pixels[(size_t)y * 2 * 44 + 2] == 0x00ff00);
    assert(pixels[(size_t)y * 2 * 44 + 3] == 0x00ff00);
    assert(pixels[((size_t)y * 2 + 2) * 44 + 2] == 0xffffff);
    assert(pixels[(size_t)y * 2 * 44] == 0x778899);
    assert(pixels[(size_t)y * 2 * 44 + 43] == 0x778899);
    assert(sb_view_focus_link(v, link) == 0);
    assert(sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, 21, 30}, 0) == 0);
    assert(pixels[(size_t)y * 2 * 44 + 2] == 0x102a43);
    free(pixels);
    sb_view_destroy(v);
}
/* An asymmetric 4x2 source makes centering and crop direction observable. */
static void check_fit(sb_fit fit, unsigned scale, int focused) {
    enum { WIDTH = 36, HEIGHT = 30, PITCH = 41 };
    const uint32_t bg = 0xddd4c4, guard = 0xabcdef, outline = 0x102a43;
    uint32_t source[8] = {0xcc0000, 0x00aa00, 0x0000cc, 0xd0b000,
                          0x00bbbb, 0xc000c0, 0x444444, 0xffffff};
    sb_node nodes[2] = {{0}};
    sb_command commands[2] = {{0}};
    sb_view view = {0};
    nodes[0].image_width = 4;
    nodes[0].image_height = 2;
    nodes[0].pixels = source;
    nodes[0].style.object_fit = fit;
    commands[0] = (sb_command){.op = SB_FILL, .x = 0, .y = 3, .w = 24, .h = 20, .color = bg};
    commands[1] =
        (sb_command){.op = SB_IMAGE, .x = 4, .y = 5, .w = 8, .h = 8, .node = 0, .link = 1};
    view.doc.nodes = nodes;
    view.doc.count = 2;
    view.layout.commands = commands;
    view.layout.count = 2;
    view.layout.width = 24;
    view.focused = focused ? 1 : 0;
    struct desk_rect frame = {3, 4, 24, 20};
    int stride = PITCH * (int)scale, rows = HEIGHT * (int)scale;
    size_t count = (size_t)stride * (size_t)rows, bytes = count * sizeof(uint32_t);
    uint32_t *full = malloc(bytes), *tiles = malloc(bytes);
    assert(full && tiles);
    for (size_t i = 0; i < count; ++i)
        full[i] = tiles[i] = guard;
    struct desk_canvas a, b;
    assert(!desk_canvas_init_scaled(&a, full, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&b, tiles, WIDTH, HEIGHT, stride, scale));
    assert(!sb_srvrui_paint(&view, &a, frame, 3));
    for (int y = 0; y < HEIGHT; y += 5)
        for (int x = 0; x < WIDTH; x += 7) {
            desk_clip(&b, (struct desk_rect){x, y, 7, 5});
            struct desk_rect old = b.clip;
            assert(!sb_srvrui_paint(&view, &b, frame, 3));
            assert(!memcmp(&old, &b.clip, sizeof(old)));
        }
    assert(!memcmp(full, tiles, bytes));
    /* The image origin in canvas space is (7,6), after viewport translation. */
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < stride; ++x) {
            int lx = x / (int)scale, ly = y / (int)scale;
            uint32_t expected = guard;
            if (lx >= frame.x && lx < frame.x + frame.w && ly >= frame.y && ly < frame.y + frame.h)
                expected = bg;
            int dx = lx - 7, dy = ly - 6;
            if (dx >= 0 && dx < 8 && dy >= 0 && dy < 8) {
                if (fit == SB_FIT_FILL)
                    expected = source[(dy / 4) * 4 + dx / 2];
                else if (fit == SB_FIT_CONTAIN) {
                    if (dy >= 2 && dy < 6)
                        expected = source[((dy - 2) / 2) * 4 + dx / 2];
                } else
                    expected = source[(dy / 4) * 4 + 1 + dx / 4];
                if (focused && (dx == 0 || dx == 7 || dy == 0 || dy == 7))
                    expected = outline;
            }
            assert(full[(size_t)y * stride + x] == expected);
        }
    free(full);
    free(tiles);
}
static void check_fit_tiny(unsigned scale, sb_fit fit) {
    uint32_t source[8] = {0x100000, 0x200000, 0x300000, 0x400000,
                          0x001000, 0x002000, 0x003000, 0x004000};
    sb_node node = {0};
    sb_command image = {.op = SB_IMAGE, .x = 1, .y = 1, .w = 2, .h = 2};
    sb_view view = {0};
    uint32_t pixels[12 * 12 * 4];
    struct desk_canvas canvas;
    node.pixels = source;
    node.image_width = 4;
    node.image_height = 2;
    node.style.object_fit = fit;
    view.doc.nodes = &node;
    view.doc.count = 1;
    view.layout.width = 8;
    view.layout.commands = &image;
    view.layout.count = 1;
    int stride = 12 * (int)scale;
    assert(!desk_canvas_init_scaled(&canvas, pixels, 12, 12, stride, scale));
    assert(!sb_srvrui_paint(&view, &canvas, (struct desk_rect){2, 2, 8, 8}, 0));
    assert(pixels[3 * scale * stride + 3 * scale] == source[1]);
    assert(pixels[4 * scale * stride + 3 * scale] == source[5]);
    assert(pixels[3 * scale * stride + 4 * scale] == source[fit == SB_FIT_FILL ? 3 : 2]);
    assert(pixels[4 * scale * stride + 4 * scale] == source[fit == SB_FIT_FILL ? 7 : 6]);
}
static void check_object_position(unsigned scale) {
    uint32_t source[] = {1, 2, 3, 4, 5, 6, 7, 8};
    sb_node node = {.pixels = source, .image_width = 4, .image_height = 2};
    sb_command image = {.op = SB_IMAGE, .w = 2, .h = 2};
    sb_view v = {.doc = {.nodes = &node, .count = 1},
                 .layout = {.commands = &image, .count = 1, .width = 4}};
    struct desk_rect frame = {0, 0, 4, 4};
    struct desk_canvas canvas;
    uint32_t pixels[64];
    int stride = 4 * (int)scale;
    assert(!desk_canvas_init_scaled(&canvas, pixels, 4, 4, stride, scale));
    for (int i = 0; i <= 2; ++i) {
        node.style.object_fit = SB_FIT_COVER;
        node.style.object_x = i * 5000 - 5000;
        image.w = image.h = 2;
        assert(!sb_srvrui_paint(&v, &canvas, frame, 0));
        assert(pixels[0] == source[i] && pixels[scale] == source[i + 1]);
        assert(pixels[stride * scale] == source[i + 4]);
        node.style.object_fit = SB_FIT_CONTAIN;
        node.style.object_y = i * 5000 - 5000;
        image.w = image.h = 4;
        assert(!sb_srvrui_paint(&v, &canvas, frame, 0));
        for (int row = 0; row < 4; ++row) {
            uint32_t expected = row == i ? 1 : row == i + 1 ? 5 : 0xffffff;
            assert(pixels[row * stride * scale] == expected);
        }
    }
    /* 26% of two unused rows is just beyond the first sample center. */
    node.style.object_y = -2400;
    assert(!sb_srvrui_paint(&v, &canvas, frame, 0));
    assert(pixels[0] == 0xffffff && pixels[stride * scale] == 1);
}
static void check_minimum_sizes(void) {
    static const struct { const char *style; int width, height; } cases[] = {
        {"min-width:20px", 20, 20},
        {"min-height:12px", 12, 12},
        {"min-width:20px;max-width:10px", 20, 20},
        {"min-height:20px;max-height:10px", 20, 20},
        {"min-width:20px;max-height:10px", 20, 10},
        {"min-height:20px;max-width:10px", 10, 20},
        {"width:4px;height:8px;min-width:12px", 12, 8},
        {"width:8px;height:4px;min-height:12px", 8, 12},
        {"height:20px;min-width:30px", 30, 20},
        {"width:20px;min-height:30px", 20, 30},
        {"box-sizing:border-box;padding:2px;border:1px solid black;min-width:30px", 24, 24}
    };
    for (size_t j = 0; j < sizeof cases / sizeof cases[0]; ++j) {
        char html[256];
        int length = snprintf(html, sizeof html, "<img src=x style='%s'>", cases[j].style);
        assert(length > 0 && (size_t)length < sizeof html);
        sb_view *v = sb_srvrui_create(NULL);
        assert(v && !sb_view_load_html(v, html, (size_t)length));
        size_t node = image_node(v);
        assert(!sb_decode_bmp(&v->doc, &v->doc.nodes[node], bmp, sizeof bmp));
        assert(!sb_view_layout(v, 100));
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(v, zoom * 100));
            size_t i;
            for (i = 0; i < v->layout.count; ++i) {
                const sb_command *c = &v->layout.commands[i];
                if (c->op == SB_IMAGE && c->node == node) {
                    assert(c->w == cases[j].width * zoom && c->h == cases[j].height * zoom);
                    break;
                }
            }
            assert(i < v->layout.count);
        }
        sb_view_destroy(v);
    }
}
/* A 2x2 image keeps its intrinsic aspect ratio when width is auto.
 * Percent heights use a definite content box, or the final padding box
 * for an absolutely positioned image. */
static void check_percentage_heights(void) {
    static const struct { const char *parent, *image; int width, height; } cases[] = {
        {"height:80px", "display:inline;height:50%", 40, 40},
        {"height:80px", "display:block;height:50%", 40, 40},
        {"", "display:inline;height:50%", 2, 2},
        {"", "display:block;height:50%", 2, 2},
        {"height:80px", "display:inline;min-height:50%", 40, 40},
        {"height:80px", "display:block;height:40px;max-height:25%", 20, 20},
        {"", "display:block;min-height:50%;max-height:50%", 2, 2},
        {"position:relative;height:80px;padding:10px", "position:absolute;top:0;left:0;height:50%", 50, 50}
    };
    for (size_t j = 0; j < sizeof cases / sizeof cases[0]; ++j) {
        char html[512];
        int length = snprintf(html, sizeof html, "<div style='%s'><img src=x style='%s'></div>",
                              cases[j].parent, cases[j].image);
        assert(length > 0 && (size_t)length < sizeof html);
        sb_view *v = sb_srvrui_create(NULL);
        assert(v && !sb_view_load_html(v, html, (size_t)length));
        size_t node = image_node(v);
        assert(!sb_decode_bmp(&v->doc, &v->doc.nodes[node], bmp, sizeof bmp));
        assert(!sb_view_layout(v, 180));
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(v, zoom * 100));
            size_t i;
            for (i = 0; i < v->layout.count; ++i) {
                const sb_command *c = &v->layout.commands[i];
                if (c->op == SB_IMAGE && c->node == node) {
                    if (c->w != cases[j].width * zoom || c->h != cases[j].height * zoom)
                        fprintf(stderr, "percentage image %zu at %d%%: got %dx%d, expected %dx%d\n", j,
                                zoom * 100, c->w, c->h, cases[j].width * zoom, cases[j].height * zoom);
                    assert(c->w == cases[j].width * zoom && c->h == cases[j].height * zoom);
                    break;
                }
            }
            assert(i < v->layout.count);
        }
        sb_view_destroy(v);
    }
}
static void check_fractional_widths(void) {
    static const struct { const char *parent, *image; int width; } cases[] = {
        {"width:200px", "width:12.5%;width:12.501%", 25},
        {"width:200px", "min-width:12.5%", 25},
        {"width:200px", "width:40px;max-width:12.5%", 25},
        {"width:200px", "box-sizing:border-box;width:12.5%;padding:2px;border:1px solid black", 19},
        {"width:200px;min-width:12.5%", "min-width:inherit", 25}
    };
    for (size_t j = 0; j < sizeof cases / sizeof cases[0]; ++j) {
        char html[512];
        int length = snprintf(html, sizeof html, "<div style='%s'><img src=x style='%s'></div>",
                              cases[j].parent, cases[j].image);
        assert(length > 0 && (size_t)length < sizeof html);
        sb_view *v = sb_srvrui_create(NULL);
        assert(v && !sb_view_load_html(v, html, (size_t)length));
        size_t node = image_node(v);
        assert(!sb_decode_bmp(&v->doc, &v->doc.nodes[node], bmp, sizeof bmp));
        assert(!sb_view_layout(v, 450));
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(v, zoom * 100));
            size_t i;
            for (i = 0; i < v->layout.count; ++i) {
                const sb_command *c = &v->layout.commands[i];
                if (c->op == SB_IMAGE && c->node == node) {
                    assert(c->w == cases[j].width * zoom && c->h == cases[j].width * zoom);
                    break;
                }
            }
            assert(i < v->layout.count);
        }
        sb_view_destroy(v);
    }
}
int main(void) {
    check_decode();
    check_page();
    check_minimum_sizes();
    check_percentage_heights();
    check_fractional_widths();
    for (unsigned scale = 1; scale <= 2; ++scale)
        for (int fit = SB_FIT_FILL; fit <= SB_FIT_COVER; ++fit)
            for (int focused = 0; focused <= 1; ++focused)
                check_fit((sb_fit)fit, scale, focused);
    for (unsigned scale = 1; scale <= 2; ++scale) {
        for (int clip = SB_BACKGROUND_BORDER; clip <= SB_BACKGROUND_CONTENT; ++clip) {
            check_border(scale, "inline", (sb_background_clip)clip);
            check_border(scale, "block", (sb_background_clip)clip);
        }
        check_object_position(scale);
        check_fit_tiny(scale, SB_FIT_FILL);
        check_fit_tiny(scale, SB_FIT_COVER);
    }
    puts("image checks passed");
    return 0;
}
