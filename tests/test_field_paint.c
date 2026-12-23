#include "core/internal.h"
#include "reading_sweep.h"
#include <assert.h>
#include <srvr_browser/srvrui.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 200, H = 110, STRIDE = W * 2 + 7, GUARD = 0x9a81b3 };
static uint32_t pixels[STRIDE * H * 2];
static const struct desk_rect frame = {5, 3, 180, 100};

static const sb_command *field_box(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_FIELD && c->node == node)
            return c;
    }
    assert(!"missing field box");
    return NULL;
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    assert(!"missing field id");
    return 0;
}
static int inside(const sb_command *c, int x, int y, int scroll) {
    int left = frame.x + c->x, top = frame.y + c->y - scroll;
    return x >= left && x < left + c->w && y >= top && y < top + c->h;
}
/* Check the entire canvas, including a pitched guard around the viewport.
 * The input text and selection must remain clipped inside their field. */
static void paint_fields(sb_view *v, size_t first, size_t disabled, int density, bool focused,
                         bool selection) {
    const sb_command *a = field_box(v, first), *b = field_box(v, disabled);
    const int scroll = 3;
    struct desk_canvas canvas;
    int blue = 0;
    int blue_left = W, blue_top = H, blue_right = 0, blue_bottom = 0;
    assert(!desk_canvas_init_scaled(&canvas, pixels, W, H, STRIDE, density));
    for (size_t i = 0; i < sizeof(pixels) / sizeof(*pixels); ++i)
        pixels[i] = GUARD;
    assert(!sb_srvrui_paint(v, &canvas, frame, scroll));
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            bool in_a = inside(a, x, y, scroll), in_b = inside(b, x, y, scroll);
            uint32_t *pixel = pixels + y * density * STRIDE + x * density;
            if (density == 2 && !in_a && !in_b)
                assert(pixel[0] == pixel[1] && pixel[0] == pixel[STRIDE] &&
                       pixel[0] == pixel[STRIDE + 1]);
            if (x < frame.x || x >= frame.x + frame.w || y < frame.y || y >= frame.y + frame.h)
                assert(*pixel == GUARD);
            else if (!in_a && !in_b)
                assert(*pixel == 0xffffff);
            if (in_a && *pixel == 0x205ca8) {
                ++blue;
                if (x < blue_left) blue_left = x;
                if (x + 1 > blue_right) blue_right = x + 1;
                if (y < blue_top) blue_top = y;
                if (y + 1 > blue_bottom) blue_bottom = y + 1;
            }
        }
    }
    int ax = frame.x + a->x, ay = frame.y + a->y - scroll;
    int bx = frame.x + b->x, by = frame.y + b->y - scroll;
    assert(pixels[ay * density * STRIDE + ax * density] == (focused ? 0x102a43 : 0x475569));
    assert(pixels[by * density * STRIDE + bx * density] == 0x8897a6);
    assert(pixels[(by + 2) * density * STRIDE + (bx + 2) * density] == 0xe2e8f0);
    assert((selection && blue > 0) || (!selection && blue == 0));
    if (focused) {
        size_t anchor, focus, after_anchor, after_focus;
        int x, y, w, h, old_scroll = v->field_scroll;
        char value[1025];
        const char *current = sb_view_field_value(v, first);
        assert(current && strlen(current) < sizeof(value));
        strcpy(value, current);
        assert(!sb_view_field_selection(v, first, &anchor, &focus));
        size_t start = anchor < focus ? anchor : focus;
        size_t end = anchor < focus ? focus : anchor;
        assert(!sb_view_field_range_rect(v, first, start, end, &x, &y, &w, &h));
        assert(w > 0 && h > 0);
        assert(!sb_view_field_selection(v, first, &after_anchor, &after_focus));
        assert(anchor == after_anchor && focus == after_focus && old_scroll == v->field_scroll);
        assert(!strcmp(value, sb_view_field_value(v, first)));
        int left = frame.x + x, top = frame.y + y - scroll;
        if (selection) {
            assert(blue_left == left && blue_top == top && blue_right == left + w &&
                   blue_bottom == top + h);
        } else {
            int unit = sb_scaled(&v->layout, 1);
            if (unit < 1) unit = 1;
            assert(w == unit);
            for (int dy = 0; dy < h * density; ++dy)
                for (int dx = 0; dx < w * density; ++dx)
                    assert(pixels[(top * density + dy) * STRIDE + left * density + dx] == 0x102a43);
        }
    }
    if (focused && !selection) {
        int x, y, height;
        assert(!sb_view_field_cursor(v, &x, &y, &height) && height > 0);
        int px = frame.x + x, py = frame.y + y - scroll;
        assert(inside(a, px, py, scroll));
        assert(pixels[py * density * STRIDE + px * density] == 0x102a43);
    }
    assert(sb_srvrui_target_at(v, frame, scroll, ax + 1, ay + 1) == first);
    assert(!sb_srvrui_target_at(v, frame, scroll, bx + 1, by + 1));
}
static void test_pixels(void) {
    const char *html =
        "<form style='padding:8px'>"
        "<input id=first style='width:80px' value='abcdefghijklmnopqrstuvwxyz0123456789'><br>"
        "<input id=disabled style='width:80px' value='disabled' disabled></form>";
    sb_view *v = sb_srvrui_create(NULL);
    size_t first, disabled, a, b;
    int end_x, home_x, y, height;
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, frame.w));
    first = by_id(v, "first");
    disabled = by_id(v, "disabled");
    assert(!strstr(sb_view_text(v), "abcdefghijklmnopqrstuvwxyz") &&
           !strstr(sb_view_text(v), "disabled"));
    assert(sb_view_focus(v, disabled) == -1 && sb_view_activate(v, disabled) == -1);
    paint_fields(v, first, disabled, 1, false, false);
    paint_fields(v, first, disabled, 2, false, false);
    assert(!sb_view_focus(v, first));
    assert(!sb_view_field_edit(v, SB_FIELD_END, 0));
    assert(v->field_scroll > 0 && !sb_view_field_cursor(v, &end_x, &y, &height));
    const sb_command *box = field_box(v, first);
    assert(box->h == 34);
    assert(end_x >= box->x && end_x < box->x + box->w && y >= box->y && height > 0);
    paint_fields(v, first, disabled, 1, true, false);
    paint_fields(v, first, disabled, 2, true, false);
    assert(!sb_view_field_edit(v, SB_FIELD_HOME, 0));
    assert(!v->field_scroll && !sb_view_field_cursor(v, &home_x, &y, &height));
    assert(home_x < end_x && home_x >= box->x);
    assert(!sb_view_field_point(v, first, box->x + box->w / 2, 0));
    assert(!sb_view_field_selection(v, first, &a, &b));
    assert(a == b && a > 0 && a < strlen(sb_view_field_value(v, first)));
    assert(!sb_view_field_select(v, 0, 4));
    paint_fields(v, first, disabled, 1, true, true);
    paint_fields(v, first, disabled, 2, true, true);
    assert(!sb_view_field_select(v, strlen(sb_view_field_value(v, first)), 0));
    paint_fields(v, first, disabled, 1, true, true);
    paint_fields(v, first, disabled, 2, true, true);
    assert(!sb_view_field_select(v, 0, strlen(sb_view_field_value(v, first))));
    assert(v->field_scroll > 0);
    paint_fields(v, first, disabled, 1, true, true);
    paint_fields(v, first, disabled, 2, true, true);
    assert(!sb_view_field_edit(v, SB_FIELD_END, 0) && v->field_scroll > 0);
    assert(!sb_view_focus(v, 0));
    assert(!sb_view_field_point(v, first, box->x + 6, 0));
    assert(!sb_view_field_selection(v, first, &a, &b) && a == 0 && b == 0);
    assert(!sb_view_focus(v, 0));
    paint_fields(v, first, disabled, 1, false, false);
    sb_view_destroy(v);
}
/* Check both axes, including the ancestor clip, for all three controls. */
static void sweep_field_bounds(sb_view *v) {
    static const int zooms[] = {50, 67, 75, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300};
    size_t place = by_id(v, "place"), disabled = 0;
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].field && v->doc.nodes[i].disabled) disabled = i;
    assert(disabled);
    typedef struct {
        int64_t left, top, right, bottom;
    } clip_rect;
    for (size_t z = 0; z < sizeof(zooms) / sizeof(zooms[0]); ++z) {
        assert(!sb_view_set_zoom(v, zooms[z]));
        for (int width = 320; width <= 800; ++width) {
            clip_rect clip[130];
            size_t depth = 0, fields = 0;
            assert(!sb_view_layout(v, width));
            clip[0] = (clip_rect){0, 0, width, sb_view_height(v)};
            for (size_t i = 0; i < v->layout.count; ++i) {
                const sb_command *c = &v->layout.commands[i];
                int64_t right = (int64_t)c->x + c->w, bottom = (int64_t)c->y + c->h;
                if (c->op == SB_PUSH_CLIP) {
                    clip_rect previous = clip[depth];
                    assert(++depth < sizeof(clip) / sizeof(clip[0]));
                    clip[depth] = (clip_rect){c->x > previous.left ? c->x : previous.left,
                                              c->y > previous.top ? c->y : previous.top,
                                              right < previous.right ? right : previous.right,
                                              bottom < previous.bottom ? bottom : previous.bottom};
                } else if (c->op == SB_POP_CLIP) {
                    assert(depth);
                    --depth;
                } else if (c->op == SB_FIELD) {
                    if (c->x < clip[depth].left || c->y < clip[depth].top ||
                        right > clip[depth].right || bottom > clip[depth].bottom) {
                        fprintf(stderr, "field %s clipped at %dpx, %d%%\n",
                                v->doc.nodes[c->node].id, width, zooms[z]);
                        assert(0);
                    }
                    ++fields;
                }
            }
            assert(!depth && fields == 3);
            assert(!sb_view_focus(v, place) && !sb_view_field_select(v, 0, 0));
            const sb_command *box = field_box(v, place);
            int x, y, w, h, cursor_x, cursor_y, cursor_h;
            assert(!sb_view_field_range_rect(v, place, 0, 0, &x, &y, &w, &h));
            assert(!sb_view_field_cursor(v, &cursor_x, &cursor_y, &cursor_h));
            int unit = sb_scaled(&v->layout, 1);
            if (unit < 1) unit = 1;
            assert(x == cursor_x && y == cursor_y && w == unit && h == cursor_h);
            assert(!sb_view_field_range_rect(v, place, 0, 1, &x, &y, &w, &h));
            assert(w > 0 && h > 0 && x >= box->x && y >= box->y &&
                   x + w <= box->x + box->w && y + h <= box->y + box->h);
            assert(!sb_view_field_range_rect(v, disabled, 0, 0, &x, &y, &w, &h));
            box = field_box(v, disabled);
            assert(w == unit && h > 0 && x >= box->x && y >= box->y &&
                   x + w <= box->x + box->w && y + h <= box->y + box->h);
        }
    }
}
static void check_fixture(const char *path) {
    char html[65536], original[65536];
    FILE *file = fopen(path, "rb");
    assert(file);
    size_t size = fread(html, 1, sizeof(html), file);
    assert(size && feof(file) && !ferror(file));
    fclose(file);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, size) && !sb_view_layout(v, 800));
    size_t place = by_id(v, "place"), sight = by_id(v, "sight");
    size_t enabled = 0, disabled = 0;
    for (size_t i = 0; i < v->doc.count; ++i) {
        if (!v->doc.nodes[i].field)
            continue;
        if (v->doc.nodes[i].disabled)
            ++disabled;
        else
            ++enabled;
    }
    assert(enabled == 2 && disabled == 1 && v->doc.nodes[place].field && v->doc.nodes[sight].field);
    assert(!v->doc.nodes[place].disabled && !v->doc.nodes[sight].disabled);
    assert(!sb_view_focus(v, place));
    const char *value = sb_view_field_value(v, place);
    assert(value && !sb_view_field_select(v, 0, strlen(value)));
    assert(!sb_view_field_insert(v, "FIELD_SENTINEL_92741"));
    assert(!strstr(sb_view_text(v), "FIELD_SENTINEL_92741"));
    assert(strlen(sb_view_text(v)) < sizeof(original) && sb_view_find(v, "sky", 0));
    strcpy(original, sb_view_text(v));
    sweep_reading_page(v, original, "sky");
    sweep_field_bounds(v);
    assert(!strcmp(sb_view_field_value(v, place), "FIELD_SENTINEL_92741"));
    sb_view_destroy(v);
}
int main(int argc, char **argv) {
    assert(argc == 1 || (argc == 3 && !strcmp(argv[2], "--sweep")));
    test_pixels();
    if (argc == 3)
        check_fixture(argv[1]);
    puts("field pixels, geometry and clipping passed");
    return 0;
}
