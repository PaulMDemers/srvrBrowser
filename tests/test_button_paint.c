#include "core/internal.h"
#include "reading_sweep.h"
#include "srvrui/atlas.h"
#include <assert.h>
#include <srvr_browser/srvrui.h>
#include <stdio.h>
#include <string.h>

enum { W = 180, H = 120, STRIDE = W * 2 + 7, GUARD = 0x9a81b3 };
static uint32_t pixels[STRIDE * H * 2], reference[STRIDE * H * 2];
static const struct desk_rect frame = {5, 3, 140, 110};

static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing button"); return 0;
}
static const sb_command *button_box(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_BUTTON && v->layout.commands[i].node == node)
            return &v->layout.commands[i];
    assert(!"missing button box"); return NULL;
}
static void paint(sb_view *v, int density) {
    struct desk_canvas canvas;
    for (size_t i = 0; i < sizeof pixels / sizeof *pixels; ++i) pixels[i] = GUARD;
    assert(!desk_canvas_init_scaled(&canvas, pixels, W, H, STRIDE, (unsigned)density));
    assert(!sb_srvrui_paint(v, &canvas, frame, 0));
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        uint32_t *p = pixels + y * density * STRIDE + x * density;
        if (x < frame.x || x >= frame.x + frame.w || y < frame.y || y >= frame.y + frame.h) {
            assert(*p == GUARD);
            if (density == 2) assert(p[1] == GUARD && p[STRIDE] == GUARD && p[STRIDE + 1] == GUARD);
        }
    }
}
static void button_pixels(void) {
    const char *html =
        "<form><button id=send>Send <span>report</span></button><br>"
        "<button id=disabled style='width:80px' disabled>Locked</button></form>";
    sb_view *v = sb_srvrui_create(NULL);
    size_t send, disabled;
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, frame.w));
    send = by_id(v, "send"); disabled = by_id(v, "disabled");
    assert(!strcmp(sb_view_button_label(v, send), "Send report"));
    assert(!strstr(sb_view_text(v), "Send") && !strstr(sb_view_text(v), "Locked"));
    assert(sb_view_focus(v, disabled) == -1 && sb_view_press_button(v, disabled) == -1);
    for (int density = 1; density <= 2; ++density) {
        const sb_command *a = button_box(v, send), *b = button_box(v, disabled);
        int ax = frame.x + a->x, ay = frame.y + a->y, bx = frame.x + b->x, by = frame.y + b->y;
        int white = 0;
        assert(a->w == sb_atlas_measure(16, "Send report").width + 24 && a->h == 34);
        assert(b->w == 80 && b->h == 34);
        assert(!sb_view_focus(v, 0) && !sb_view_press_button(v, 0));
        paint(v, density);
        assert(pixels[ay * density * STRIDE + ax * density] == 0x103f41);
        assert(pixels[(ay + 4) * density * STRIDE + (ax + 4) * density] == 0x18575a);
        assert(pixels[by * density * STRIDE + bx * density] == 0x8897a6);
        assert(pixels[(by + 4) * density * STRIDE + (bx + 4) * density] == 0xcbd5d5);
        for (int y = ay + 3; y < ay + a->h - 3; ++y)
            for (int x = ax + 3; x < ax + a->w - 3; ++x)
                if (pixels[y * density * STRIDE + x * density] == 0xffffff) ++white;
        assert(white && sb_srvrui_target_at(v, frame, 0, ax + 2, ay + 2) == send);
        assert(!sb_srvrui_target_at(v, frame, 0, bx + 2, by + 2));
        assert(!sb_view_focus(v, send)); paint(v, density);
        assert(pixels[ay * density * STRIDE + ax * density] == 0x102a43);
        assert(pixels[(ay + 1) * density * STRIDE + (ax + 1) * density] == 0xffdc77);
        assert(!sb_view_press_button(v, send)); paint(v, density);
        assert(pixels[(ay + 4) * density * STRIDE + (ax + 4) * density] == 0x103f41);
        assert(!sb_view_press_button(v, 0));
        {
            struct desk_canvas canvas;
            struct desk_rect restricted = {ax + 4, ay + 4, 10, 8};
            for (size_t i = 0; i < sizeof pixels / sizeof *pixels; ++i) pixels[i] = GUARD;
            assert(!desk_canvas_init_scaled(&canvas, pixels, W, H, STRIDE, (unsigned)density));
            desk_clip(&canvas, restricted);
            assert(!sb_srvrui_paint(v, &canvas, frame, 0));
            assert(pixels[ay * density * STRIDE + ax * density] == GUARD);
            assert(pixels[(ay + 5) * density * STRIDE + (ax + 5) * density] != GUARD);
        }
    }
    for (int zoom = 50; zoom <= 300; zoom += 50) {
        assert(!sb_view_set_zoom(v, zoom));
        const sb_command *a = button_box(v, send);
        assert(a->w > 0 && a->w <= frame.w && a->font_size == (16 * zoom + 50) / 100);
        paint(v, 1); paint(v, 2);
    }
    {
        const char *sized = "<button id=sized style='width:120px;max-width:45px'>Go</button>";
        assert(!sb_view_set_zoom(v, 100));
        assert(!sb_view_load_html(v, sized, strlen(sized)));
        size_t sized_node = by_id(v, "sized");
        assert(button_box(v, sized_node)->w == 45);
        assert(!sb_view_set_zoom(v, 150) && button_box(v, sized_node)->w == 68);
    }
    sb_view_destroy(v);
}
static sb_metrics bounded_measure(void *context, int size, const char *text) {
    size_t *largest = context, length = strlen(text);
    if (length > *largest) *largest = length;
    return sb_atlas_measure(size, text);
}
static void long_caption(void) {
    const char *prefix = "<button>";
    const char *suffix = "</button>";
    const char *expected = "<button style='width:140px'>WWWWWW\xe2\x80\xa6</button>";
    char html[12000]; size_t at = strlen(prefix), largest = 0;
    sb_view *v = sb_srvrui_create(NULL), *reference_view = sb_srvrui_create(NULL);
    assert(v && reference_view);
    memcpy(html, prefix, at); memset(html + at, 'W', 10000); at += 10000;
    memcpy(html + at, suffix, strlen(suffix) + 1);
    v->measure = bounded_measure; v->context = &largest;
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, frame.w));
    assert(largest <= 515);
    assert(!sb_view_load_html(reference_view, expected, strlen(expected)) &&
           !sb_view_layout(reference_view, frame.w));
    for (int density = 1; density <= 2; ++density) {
        largest = 0; paint(v, density); assert(largest > 0 && largest <= 515);
        memcpy(reference, pixels, sizeof pixels);
        paint(reference_view, density); assert(!memcmp(reference, pixels, sizeof pixels));
    }
    sb_view_destroy(v); sb_view_destroy(reference_view);
}
static void sweep_fixture(const char *path) {
    char html[65536], original[65536];
    FILE *file = fopen(path, "rb"); assert(file);
    size_t size = fread(html, 1, sizeof html, file);
    assert(size && feof(file) && !ferror(file)); fclose(file);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, size) && !sb_view_layout(v, 800));
    size_t send = by_id(v, "send");
    assert(!sb_view_focus(v, send) && sb_view_find(v, "report", 0));
    assert(strlen(sb_view_text(v)) < sizeof original); strcpy(original, sb_view_text(v));
    sweep_reading_page(v, original, "report");
    assert(sb_view_focused(v) == send);
    sb_view_destroy(v);
}
int main(int argc, char **argv) {
    assert(argc == 1 || (argc == 3 && !strcmp(argv[2], "--sweep")));
    button_pixels();
    long_caption();
    if (argc == 3) sweep_fixture(argv[1]);
    puts("button pixels, geometry and clipping passed");
    return 0;
}
