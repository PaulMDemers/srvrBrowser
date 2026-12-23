#include "core/internal.h"
#include "reading_sweep.h"
#include "srvrui/atlas.h"
#include <assert.h>
#include <srvr_browser/srvrui.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 180, H = 120, STRIDE = W * 2 + 7, GUARD = 0x9a81b3 };
static uint32_t pixels[STRIDE * H * 2];
static uint32_t first_paint[STRIDE * H * 2];
static const struct desk_rect frame = {5, 3, 140, 110};

static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing select"); return 0;
}
static const sb_command *choice_box(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_CHOICE && v->layout.commands[i].node == node)
            return &v->layout.commands[i];
    assert(!"missing select box"); return NULL;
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
static void pixels_and_selection(void) {
    const char *html =
        "<select id=choice style='width:80px'><option>One</option>"
        "<option disabled>Hidden choice</option><option>Three with a very long label</option></select><br>"
        "<select id=disabled style='width:80px' disabled><option>Disabled</option></select>";
    sb_view *v = sb_srvrui_create(NULL);
    size_t choice, disabled;
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, frame.w));
    choice = by_id(v, "choice"); disabled = by_id(v, "disabled");
    assert(sb_view_option_count(v, choice) == 3 && sb_view_selected_index(v, choice) == 0);
    assert(!strstr(sb_view_text(v), "One") && !strstr(sb_view_text(v), "Three"));
    assert(sb_view_focus(v, disabled) == -1 && sb_view_choose(v, disabled, 0) == -1);
    for (int density = 1; density <= 2; ++density) {
        const sb_command *a, *b;
        size_t changed = 0;
        assert(!sb_view_choose(v, choice, 0) && !sb_view_focus(v, choice));
        a = choice_box(v, choice); b = choice_box(v, disabled);
        assert(a->w == 80 && a->h == 34 && a->font_size == 16);
        paint(v, density);
        int ax = frame.x + a->x, ay = frame.y + a->y;
        int bx = frame.x + b->x, by = frame.y + b->y;
        assert(pixels[ay * density * STRIDE + ax * density] == 0x102a43);
        assert(pixels[(ay + 1) * density * STRIDE + (ax + 1) * density] == 0xffdc77);
        assert(pixels[by * density * STRIDE + bx * density] == 0x8897a6);
        assert(pixels[(by + 2) * density * STRIDE + (bx + 2) * density] == 0xe2e8f0);
        assert(sb_srvrui_target_at(v, frame, 0, ax + 1, ay + 1) == choice);
        assert(!sb_srvrui_target_at(v, frame, 0, bx + 1, by + 1));
        memcpy(first_paint, pixels, sizeof pixels);
        assert(sb_view_choose(v, choice, 1) == -1 && sb_view_selected_index(v, choice) == 0);
        assert(!sb_view_choose(v, choice, 2) && sb_view_selected_index(v, choice) == 2);
        paint(v, density);
        for (int y = ay + 2; y < ay + a->h - 2; ++y)
            for (int x = ax + 6; x < ax + a->w - 20; ++x)
                if (pixels[y * density * STRIDE + x * density] !=
                    first_paint[y * density * STRIDE + x * density]) ++changed;
        assert(changed);
        /* A long selected label cannot paint into the chevron area. */
        for (int y = ay + 2; y < ay + a->h - 2; ++y)
            for (int x = ax + a->w - 20; x < ax + a->w - 2; ++x)
                assert(pixels[y * density * STRIDE + x * density] ==
                       first_paint[y * density * STRIDE + x * density]);
        {
            struct desk_canvas canvas;
            struct desk_rect restricted = {ax + 10, ay + 5, 12, 8};
            for (size_t i = 0; i < sizeof pixels / sizeof *pixels; ++i) pixels[i] = GUARD;
            assert(!desk_canvas_init_scaled(&canvas, pixels, W, H, STRIDE, (unsigned)density));
            desk_clip(&canvas, restricted);
            assert(!sb_srvrui_paint(v, &canvas, frame, 0));
            assert(pixels[ay * density * STRIDE + ax * density] == GUARD);
            assert(pixels[(ay + 6) * density * STRIDE + (ax + 11) * density] != GUARD);
        }
    }
    for (int zoom = 50; zoom <= 300; zoom += 50) {
        assert(!sb_view_set_zoom(v, zoom));
        const sb_command *a = choice_box(v, choice);
        assert(a->w == (80 * zoom + 50) / 100 && a->font_size == (16 * zoom + 50) / 100);
        paint(v, 1); paint(v, 2);
    }
    sb_view_destroy(v);
}
static sb_metrics bounded_measure(void *context, int size, const char *text) {
    size_t *largest = context, length = strlen(text);
    if (length > *largest) *largest = length;
    return sb_atlas_measure(size, text);
}
static sb_metrics scalar_measure(void *context, int size, const char *text) {
    int count = 0;
    (void)context; (void)size;
    for (const unsigned char *s = (const unsigned char *)text; *s; ++s)
        if ((*s & 0xc0) != 0x80) ++count;
    return (sb_metrics){count, 1, 0};
}
static int combining_boundaries(const char *text, size_t length, unsigned char *map) {
    for (size_t i = 0; i <= length; ++i)
        map[i] = i == length || ((unsigned char)text[i] & 0xc0) != 0x80;
    if (length >= 3 && text[0] == 'e' && (unsigned char)text[1] == 0xcc &&
        (unsigned char)text[2] == 0x81) map[1] = 0;
    return 0;
}
static void ellipsis_helper_checks(void) {
    char out[32], alias[32] = "abcdefgh", bounded[8];
    assert(!sb_ellipsize("e\xcc\x81XXXX", out, sizeof out, 16, 2,
                         scalar_measure, NULL, combining_boundaries));
    assert(!strcmp(out, "\xe2\x80\xa6"));
    assert(!sb_ellipsize(alias, alias, sizeof alias, 16, 4, scalar_measure, NULL, NULL));
    assert(!strcmp(alias, "abc\xe2\x80\xa6"));
    assert(!sb_ellipsize("ABCDEFGHIJK", bounded, sizeof bounded, 16, 100,
                         scalar_measure, NULL, NULL));
    assert(!strcmp(bounded, "ABCD\xe2\x80\xa6"));
}
static void ellipsis_checks(void) {
    char html[12000], expected[512];
    const char *prefix = "<select style='width:80px'><option>";
    const char *suffix = "</option></select>";
    sb_view *long_view = sb_srvrui_create(NULL), *expected_view = sb_srvrui_create(NULL);
    size_t largest = 0, at = strlen(prefix);
    assert(long_view && expected_view);
    memcpy(html, prefix, at); memset(html + at, 'W', 10000); at += 10000;
    memcpy(html + at, suffix, strlen(suffix) + 1);
    assert(!sb_view_load_html(long_view, html, strlen(html)) && !sb_view_layout(long_view, frame.w));
    int written = snprintf(expected, sizeof expected, "%sWW\xe2\x80\xa6%s", prefix, suffix);
    assert(written > 0 && (size_t)written < sizeof expected);
    assert(!sb_view_load_html(expected_view, expected, (size_t)written) &&
           !sb_view_layout(expected_view, frame.w));
    long_view->measure = bounded_measure; long_view->context = &largest;
    for (int density = 1; density <= 2; ++density) {
        largest = 0; paint(long_view, density);
        assert(largest > 0 && largest <= 515);
        memcpy(first_paint, pixels, sizeof pixels);
        paint(expected_view, density);
        assert(!memcmp(first_paint, pixels, sizeof pixels));
    }
    sb_view_destroy(long_view); sb_view_destroy(expected_view);
}
static void chevron_checks(void) {
    const char *html = "<select id=pick style='width:80px'><option>One</option></select>";
    const int zooms[] = {100, 110};
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, frame.w));
    size_t pick = by_id(v, "pick");
    for (size_t z = 0; z < sizeof zooms / sizeof zooms[0]; ++z) {
        assert(!sb_view_set_zoom(v, zooms[z]));
        const sb_command *c = choice_box(v, pick);
        int width = sb_scaled(&v->layout, 10), height = sb_scaled(&v->layout, 5);
        int stroke = sb_scaled(&v->layout, 2), pad = sb_scaled(&v->layout, 6);
        int x0 = frame.x + c->x + c->w - pad - width - stroke + 1;
        int y0 = frame.y + c->y + (c->h - height - stroke) / 2;
        int aw = width + stroke - 1, ah = height + stroke, count = 0, head = 0, tail = 0;
        unsigned char ink[32 * 32] = {0}, seen[32 * 32] = {0}; int queue[32 * 32];
        assert(aw <= 32 && ah <= 32 && stroke >= 2);
        paint(v, 1);
        for (int y = 0; y < ah; ++y) for (int x = 0; x < aw; ++x) {
            int k = y * aw + x;
            ink[k] = pixels[(y0 + y) * STRIDE + x0 + x] == 0x102a43;
            if (ink[k]) { ++count; if (!tail) { queue[tail++] = k; seen[k] = 1; } }
        }
        assert(count);
        for (int y = 0; y < ah; ++y) for (int x = 0; x < aw; ++x)
            assert(ink[y * aw + x] == ink[y * aw + aw - 1 - x]);
        while (head < tail) {
            int k = queue[head++], x = k % aw, y = k / aw;
            for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                int xx = x + dx, yy = y + dy, q;
                if (xx < 0 || yy < 0 || xx >= aw || yy >= ah) continue;
                q = yy * aw + xx;
                if (ink[q] && !seen[q]) { seen[q] = 1; queue[tail++] = q; }
            }
        }
        assert(tail == count);
    }
    sb_view_destroy(v);
}
static void out_of_flow_text(void) {
    const char *html =
        "<div style='position:relative;height:80px'>"
        "<div style='position:absolute;left:5px;top:8px'>"
        "<select id=floating><option>Secret option</option><option>Another option</option></select>"
        "</div></div><p>After</p>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 300));
    size_t choice = by_id(v, "floating");
    const sb_command *box = choice_box(v, choice);
    assert(box->x == 5 && box->y == 8);
    assert(strstr(sb_view_text(v), "After") && !strstr(sb_view_text(v), "Secret option") &&
           !strstr(sb_view_text(v), "Another option"));
    assert(!sb_view_choose(v, choice, 1) && sb_view_selected_index(v, choice) == 1);
    assert(!strstr(sb_view_text(v), "Another option"));
    sb_view_destroy(v);
}
static void sweep_fixture(const char *path) {
    char html[65536], original[65536];
    FILE *file = fopen(path, "rb");
    assert(file);
    size_t size = fread(html, 1, sizeof html, file);
    assert(size && feof(file) && !ferror(file)); fclose(file);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, size) && !sb_view_layout(v, 800));
    size_t sky = by_id(v, "sky");
    assert(sb_view_selected_index(v, sky) == 2);
    assert(!sb_view_focus(v, sky) && !sb_view_choose(v, sky, 0));
    assert(sb_view_find(v, "weather", 0));
    assert(strlen(sb_view_text(v)) < sizeof original);
    strcpy(original, sb_view_text(v));
    sweep_reading_page(v, original, "weather");
    assert(sb_view_selected_index(v, sky) == 0);
    sb_view_destroy(v);
}
int main(int argc, char **argv) {
    assert(argc == 1 || (argc == 3 && !strcmp(argv[2], "--sweep")));
    pixels_and_selection();
    ellipsis_checks();
    ellipsis_helper_checks();
    chevron_checks();
    out_of_flow_text();
    if (argc == 3) sweep_fixture(argv[1]);
    puts("choice pixels, geometry and clipping passed");
    return 0;
}
