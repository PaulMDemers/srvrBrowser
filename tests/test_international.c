#include "core/internal.h"
#include "srvrui/atlas.h"
#include "srvrui/coretext.h"
#include <srvr_browser/coretext.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static const sb_command *run(sb_view *v, const char *text) {
    for (size_t i = 0; i < v->layout.count; i++) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && !strcmp(c->text, text)) return c;
    }
    assert(0);
    return NULL;
}

static void render(sb_view *v, unsigned scale) {
    enum { WIDTH = 250, HEIGHT = 210, STRIDE = WIDTH + 7 };
    size_t bytes = STRIDE * HEIGHT * scale * scale * sizeof(uint32_t);
    uint32_t *all = malloc(bytes), *tiles = malloc(bytes);
    assert(all && tiles);
    memset(all, 0x99, bytes);
    memset(tiles, 0x99, bytes);
    struct desk_canvas a, b;
    assert(!desk_canvas_init_scaled(&a, all, WIDTH, HEIGHT, STRIDE * (int)scale, scale));
    assert(!desk_canvas_init_scaled(&b, tiles, WIDTH, HEIGHT, STRIDE * (int)scale, scale));
    const struct desk_rect frame = {5, 4, 240, 200};
    assert(!sb_srvrui_paint(v, &a, frame, 0));
    for (int y = 0; y < HEIGHT; y += 31)
        for (int x = 0; x < WIDTH; x += 37) {
            desk_clip(&b, (struct desk_rect){x, y, 37, 31});
            struct desk_rect before = b.clip;
            assert(!sb_srvrui_paint(v, &b, frame, 0));
            assert(!memcmp(&b.clip, &before, sizeof(before)));
        }
    assert(!memcmp(all, tiles, bytes));
    int highlight = 0;
    for (size_t i = 0; i < bytes / sizeof(uint32_t); i++) {
        size_t x = i % (STRIDE * scale) / scale, y = i / (STRIDE * scale) / scale;
        if (x < 5 || x >= 245 || y < 4 || y >= 204) assert(all[i] == 0x99999999);
        if (all[i] == 0x205ca8) ++highlight;
    }
    assert(highlight > 20);
    free(all);
    free(tiles);
}

int main(void) {
    const char *html = "<p>Cafe&#x301;</p><p>Σελήνη</p><p>القمر</p>"
        "<p>👩‍🚀</p><p>月が昇ると、山の上に細い雲が見えました。</p>";
    sb_view *v = sb_srvrui_create_coretext(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 240));
    const char *plain = sb_view_text(v);
    assert(!strncmp(plain, "Cafe\xcc\x81\n", 7));
    assert(v->layout.graphemes && !sb_view_select(v, 3, 6));
    assert(sb_view_select(v, 3, 4) == -1 && !sb_view_find(v, "Cafe", 0));
    assert(sb_view_find(v, "Cafe\xcc\x81", 0));
    assert(sb_view_select(v, 0, 1) == 0);
    assert(!sb_view_find(v, "👩", 0) && sb_view_find(v, "👩‍🚀", 0));
    const sb_command *accent = run(v, "Cafe\xcc\x81");
    for (int x = 0; x <= accent->w; ++x)
        assert(sb_view_caret_at(v, x, accent->y + 1) != 4);
    const sb_command *arabic = run(v, "القمر");
    assert(sb_view_caret_at(v, 0, arabic->y + 1) == arabic->text_offset + strlen(arabic->text));
    assert(sb_view_caret_at(v, arabic->w, arabic->y + 1) == arabic->text_offset);
    assert(sb_view_find(v, "القمر", 0));
    render(v, 1);
    render(v, 2);
    assert(sb_view_find(v, "山の上に細い雲", 0));
    const int original = sb_view_height(v);
    assert(!sb_view_layout(v, 72) && sb_view_height(v) > original);
    size_t length;
    const char *slice = sb_view_selection(v, &length);
    assert(slice && length == strlen("山の上に細い雲") && !memcmp(slice, "山の上に細い雲", length));
    assert(!sb_view_set_zoom(v, 150) && sb_view_selection_y(v) >= 0);
    assert(sb_atlas_covers(16, "Crème brûlée") && !sb_atlas_covers(16, "月"));
    /* An emoji ZWJ sequence remains one cluster even at a width too small
     * to contain it; the following character wraps without changing text. */
    const char *wrapped = "<p style='overflow-wrap:break-word'>👩‍🚀X</p>";
    assert(!sb_view_set_zoom(v, 100));
    assert(!sb_view_load_html(v, wrapped, strlen(wrapped)));
    int emoji_width = sb_ct_measure(16, "👩‍🚀").width;
    assert(emoji_width > 0 && !sb_view_layout(v, emoji_width));
    const sb_command *emoji = run(v, "👩‍🚀");
    const sb_command *after = run(v, "X");
    assert(after->y > emoji->y);
    assert(!strcmp(sb_view_text(v), "👩‍🚀X"));
    size_t emoji_bytes = strlen("👩‍🚀");
    assert(!sb_view_select(v, 0, emoji_bytes));
    assert(sb_view_select(v, 0, strlen("👩")) == -1);
    assert(!sb_view_layout(v, 1));
    assert(run(v, "👩‍🚀") && run(v, "X")->y > run(v, "👩‍🚀")->y);
    slice = sb_view_selection(v, &length);
    assert(slice && length == emoji_bytes && !memcmp(slice, "👩‍🚀", length));
    assert(!sb_view_set_zoom(v, 150));
    assert(!sb_view_load_html(v, "Plain", 5) && !v->layout.graphemes);
    assert(run(v, "Plain")->w == sb_atlas_measure(24, "Plain").width);
    sb_view_destroy(v);
    puts("International integration checks passed");
    return 0;
}
