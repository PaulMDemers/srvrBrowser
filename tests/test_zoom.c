#include "core/internal.h"
#include <assert.h>
#include <stdio.h>

static sb_metrics metrics(void *ctx, int size, const char *text) {
    int *stop = ctx;
    assert(size >= 4 && size <= 288);
    if (*stop && size >= *stop) return (sb_metrics){-1, 0, 0};
    return (sb_metrics){(int)strlen(text) * size / 2, size - size / 4, size / 4};
}

static const sb_command *word(sb_view *v, const char *target) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && !strcmp(c->text, target)) return c;
    }
    assert(0);
    return NULL;
}

static void responsive_scroll_checks(void) {
    const char *html =
        "<style>@media screen and (max-width:200px){.wide{display:none}}"
        "@media screen and (min-width:201px){.narrow{display:none}}</style>"
        "<p>intro</p><div class=wide>wide extra words appear above the reading line and vanish</div>"
        "<div class=narrow>brief</div>"
        "<p>alpha beta gamma delta epsilon zeta eta theta iota middle kappa lambda mu</p>"
        "<p>target</p>"
        "<p>tail content continues through many lines of normal text for a clear scroll anchor</p>";
    int stop = 0, expected;
    sb_scroll_position saved;
    sb_view *v = sb_view_create(metrics, &stop, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 300));
    saved = sb_view_capture_scroll(v, word(v, "target")->y + 3);
    assert(!sb_view_layout(v, 150));
    expected = word(v, "target")->y + 3;
    assert(sb_view_restore_scroll(v, saved) == expected);
    saved = sb_view_capture_scroll(v, expected);
    assert(!sb_view_layout(v, 300));
    assert(sb_view_restore_scroll(v, saved) == word(v, "target")->y + 3);
    {
        char anchor_word[64]; size_t n = 0;
        saved = sb_view_capture_scroll(v, word(v, "middle")->y + 3);
        assert(saved.source_node && saved.source_offset > 0);
        while (sb_view_text(v)[saved.text_offset + n] &&
               sb_view_text(v)[saved.text_offset + n] != ' ' &&
               sb_view_text(v)[saved.text_offset + n] != '\n' && n + 1 < sizeof anchor_word) {
            anchor_word[n] = sb_view_text(v)[saved.text_offset + n]; ++n;
        }
        anchor_word[n] = 0; assert(n);
        assert(!sb_view_layout(v, 150));
        assert(sb_view_restore_scroll(v, saved) == word(v, anchor_word)->y + 3);
        assert(!sb_view_layout(v, 300));
    }
    saved = sb_view_capture_scroll(v, word(v, "vanish")->y + 2);
    assert(saved.height > 0 && !sb_view_layout(v, 150));
    assert(sb_view_restore_scroll(v, saved) ==
           (int)((int64_t)saved.offset * sb_view_height(v) / saved.height));
    sb_view_destroy(v);
}
int main(void) {
    const char *html = "<style>body{padding:10px} section{border:2px solid #123456;"
        "margin-top:4px;padding:6px} a{font-size:1.25em}</style>"
        "<section id='note'><a href='#note'>moon rise</a> over the water</section>";
    int stop = 0;
    sb_view *v = sb_view_create(metrics, &stop, NULL);
    sb_view *other = sb_view_create(metrics, &stop, NULL);
    assert(v && other && sb_view_zoom(v) == 100);
    assert(sb_view_set_zoom(NULL, 100) == -1 && !sb_view_zoom(NULL));
    assert(!sb_view_set_zoom(v, 150));
    assert(!sb_view_load_html(v, html, strlen(html)) && sb_view_zoom(v) == 150);
    assert(!sb_view_layout(v, 180));
    const sb_command *moon = word(v, "moon");
    assert(moon->x == 27 && moon->y == 33 && moon->w == 60 && moon->font_size == 30);
    assert(sb_view_fragment_y(v, "#note") == 21);
    assert(sb_view_zoom(other) == 100);
    size_t link = sb_view_focus_next(v, 0);
    assert(link && sb_view_link_at(v, 27, 33) == link);
    assert(sb_view_find(v, "moon rise", 0));
    assert(sb_view_text_y(v, 0) == 33 && sb_view_text_y(v, SIZE_MAX) == -1);
    assert(sb_view_caret_at(v, 42, 33) == 1);
    sb_scroll_position top = sb_view_capture_scroll(v, 0);
    sb_scroll_position reading = sb_view_capture_scroll(v, 36);
    assert(reading.source_node == 0);
    assert(sb_view_restore_scroll(v, reading) == 36);
    assert(!sb_view_set_zoom(v, 150));
    assert(v->parses == 1 && v->reflows == 1);
    size_t bytes = v->used;
    assert(sb_view_set_zoom(v, 49) == -1 && sb_view_set_zoom(v, 301) == -1);
    stop = 31;
    assert(sb_view_set_zoom(v, 200) == -1 && *sb_view_error(v));
    assert(sb_view_zoom(v) == 150 && word(v, "moon") == moon && v->used == bytes);
    assert(sb_view_focused_link(v) == link && sb_view_selection_y(v) == 33);
    stop = 0;
    assert(!sb_view_set_zoom(v, 200));
    assert(sb_view_fragment_y(v, "#note") == 28 && sb_view_selection_y(v) == 44);
    assert(sb_view_restore_scroll(v, top) == 0);
    assert(sb_view_restore_scroll(v, reading) == 48);
    assert(sb_view_link_at(v, 36, 44) == link && sb_view_link_at(v, 27, 33) == 0);
    assert(word(v, "rise")->y > word(v, "moon")->y);
    assert(sb_view_focused_link(v) == link && !*sb_view_error(v));
    size_t n;
    const char *slice = sb_view_selection(v, &n);
    assert(slice && n == 9 && !memcmp(slice, "moon rise", n));
    sb_scroll_position second_line = sb_view_capture_scroll(v, word(v, "rise")->y);
    assert(!sb_view_layout(v, 520));
    assert(word(v, "rise")->y == word(v, "moon")->y);
    assert(sb_view_restore_scroll(v, second_line) == word(v, "rise")->y);
    assert(v->parses == 1 && v->reflows == 3 && sb_view_zoom(v) == 200);
    assert(!sb_view_set_zoom(v, 50) && word(v, "moon")->font_size == 10);
    assert(!sb_view_set_zoom(v, 300) && word(v, "moon")->font_size == 60);
    assert(!sb_view_load_html(v, html, strlen(html)) && sb_view_zoom(v) == 300);
    assert(word(v, "moon")->font_size == 60 && v->parses == 2);
    assert(!sb_view_set_zoom(v, 100) && word(v, "moon")->font_size == 20);
    sb_view_destroy(other);
    sb_view_destroy(v);
    responsive_scroll_checks();
    puts("zoom checks passed");
    return 0;
}
