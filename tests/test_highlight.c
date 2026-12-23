#include "core/internal.h"
#include <assert.h>
#include <srvr_browser/srvrui.h>
#include <stdio.h>
#include <stdlib.h>

static const sb_command *find_word(const sb_view *v, const char *word) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_TEXT && !strcmp(v->layout.commands[i].text, word))
            return &v->layout.commands[i];
    return NULL;
}

static void paint_test(sb_view *v, unsigned scale, int scroll, const sb_command *word) {
    enum { WIDTH = 180, HEIGHT = 105, PITCH = 187 };
    const struct desk_rect frame = {7, 11, 150, 80};
    int stride = PITCH * (int)scale, rows = HEIGHT * (int)scale;
    size_t bytes = (size_t)stride * (size_t)rows * sizeof(uint32_t);
    uint32_t *original = malloc(bytes), *selected = malloc(bytes), *reverse = malloc(bytes),
             *tiles = malloc(bytes), *restored = malloc(bytes);
    assert(original && selected && reverse && tiles && restored);
    memset(original, 0xaa, bytes);
    memset(selected, 0xaa, bytes);
    memset(reverse, 0xaa, bytes);
    memset(tiles, 0xaa, bytes);
    memset(restored, 0xaa, bytes);
    struct desk_canvas a, b, c, d, e;
    assert(!desk_canvas_init_scaled(&a, original, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&b, selected, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&c, reverse, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&d, tiles, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&e, restored, WIDTH, HEIGHT, stride, scale));
    assert(!sb_view_select(v, 0, 0));
    assert(!sb_srvrui_paint(v, &a, frame, scroll));
    size_t first = word->text_offset + 1, last = word->text_offset + strlen(word->text) - 1;
    assert(!sb_view_select(v, first, last));
    assert(!sb_srvrui_paint(v, &b, frame, scroll));
    assert(!sb_view_select(v, last, first));
    assert(!sb_srvrui_paint(v, &c, frame, scroll));
    assert(!memcmp(selected, reverse, bytes));
    for (int y = 0; y < HEIGHT; y += 17) {
        for (int x = 0; x < WIDTH; x += 23) {
            desk_clip(&d, (struct desk_rect){x, y, 23, 17});
            struct desk_rect prior = d.clip;
            assert(!sb_srvrui_paint(v, &d, frame, scroll));
            assert(!memcmp(&prior, &d.clip, sizeof(prior)));
        }
    }
    assert(!memcmp(selected, tiles, bytes));
    int x1 = frame.x + word->x + sb_text_advance(v, word, 1);
    int x2 = frame.x + word->x + sb_text_advance(v, word, strlen(word->text) - 1);
    int top = frame.y + word->y - scroll;
    assert(x2 > x1 && top >= frame.y && top < frame.y + frame.h);
    int bg = 0, white = 0, outside_unchanged = 1;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < stride; ++x) {
            int lx = x / (int)scale, ly = y / (int)scale;
            size_t i = (size_t)y * (size_t)stride + (size_t)x;
            if (lx >= x1 && lx < x2 && ly >= top && ly < top + word->h) {
                if (selected[i] == 0x205ca8)
                    ++bg;
                if (selected[i] == 0xffffff)
                    ++white;
            }
            if (lx < frame.x || lx >= frame.x + frame.w || ly < frame.y || ly >= frame.y + frame.h)
                if (selected[i] != 0xaaaaaaaa)
                    outside_unchanged = 0;
            if (ly >= top && ly < top + word->h && (lx < x1 || lx >= x2))
                assert(selected[i] == original[i]);
        }
    }
    assert(bg > 0 && white > 0 && outside_unchanged);
    size_t sample = (size_t)(top * (int)scale) * (size_t)stride + (size_t)(x1 * (int)scale);
    assert(selected[sample] == 0x205ca8);
    assert(original[sample] == (v->focused ? 0xffdc77 : 0xffffff));
    assert(!sb_view_select(v, word->text_offset, word->text_offset + strlen(word->text)));
    memset(reverse, 0xaa, bytes);
    assert(!sb_srvrui_paint(v, &c, frame, scroll));
    size_t first_pixel =
        (size_t)(top * (int)scale) * (size_t)stride + (size_t)((frame.x + word->x) * (int)scale);
    assert(reverse[first_pixel] == 0x205ca8 && selected[first_pixel] != 0x205ca8);
    assert(!sb_view_select(v, first, first));
    assert(!sb_srvrui_paint(v, &e, frame, scroll));
    assert(!memcmp(original, restored, bytes));
    free(original);
    free(selected);
    free(reverse);
    free(tiles);
    free(restored);
}

int main(void) {
    const char html[] = "<body><p>before<br>again<br>third</p>"
                        "<p><a href='#end'>alphabetical</a></p>"
                        "<p id='end'>afterward</p></body>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 150));
    const sb_command *link = find_word(v, "alphabetical");
    assert(link && link->link && link->text_offset != SIZE_MAX);
    assert(!sb_view_focus_link(v, link->link));
    for (unsigned scale = 1; scale <= 2; ++scale)
        paint_test(v, scale, 35, link);
    assert(!sb_view_focus_link(v, 0));
    for (unsigned scale = 1; scale <= 2; ++scale)
        paint_test(v, scale, 35, link);
    sb_view_destroy(v);
    puts("Selection highlight tests passed");
    return 0;
}
