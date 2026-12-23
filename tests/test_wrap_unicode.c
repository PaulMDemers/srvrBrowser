#include "core/internal.h"
#include "srvrui/atlas.h"
#include <srvr_browser/accessibility.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static const sb_command *text_run(const sb_view *view, const char *text) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_TEXT && !strcmp(c->text, text)) return c;
    }
    assert(!"missing text run");
    return NULL;
}

static void compare_paint(sb_view *wrapped, sb_view *explicit_break, int width, unsigned scale) {
    enum { HEIGHT = 100, PITCH = 128 };
    size_t count = (size_t)PITCH * HEIGHT * scale * scale;
    uint32_t *a = malloc(count * sizeof(*a)), *b = malloc(count * sizeof(*b));
    assert(a && b && width <= PITCH);
    for (size_t i = 0; i < count; ++i) a[i] = b[i] = 0x98765432;
    struct desk_canvas ca, cb;
    assert(!desk_canvas_init_scaled(&ca, a, PITCH, HEIGHT, PITCH * (int)scale, scale));
    assert(!desk_canvas_init_scaled(&cb, b, PITCH, HEIGHT, PITCH * (int)scale, scale));
    struct desk_rect frame = {0, 0, width, HEIGHT};
    assert(!sb_srvrui_paint(wrapped, &ca, frame, 0));
    assert(!sb_srvrui_paint(explicit_break, &cb, frame, 0));
    assert(!memcmp(a, b, count * sizeof(*a)));
    free(a);
    free(b);
}

int main(void) {
    const char *html = "<p style='overflow-wrap:anywhere'><a href='#x'>A"
                       "<span>\xcc\x81</span>B</a></p>";
    const char *reference = "<p><a href='#x'>A<span>\xcc\x81</span><br>B</a></p>";
    sb_view *v = sb_srvrui_create(NULL), *ref = sb_srvrui_create(NULL);
    assert(v && ref);
    int width = sb_atlas_measure(16, "A").width + sb_atlas_measure(16, "\xcc\x81").width;
    assert(width > 0 && width < 128 && sb_atlas_measure(16, "B").width > 0);
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, width));
    assert(!sb_view_load_html(ref, reference, strlen(reference)) && !sb_view_layout(ref, width));
    const sb_command *base = text_run(v, "A"), *mark = text_run(v, "\xcc\x81");
    const sb_command *last = text_run(v, "B");
    assert(base->y == mark->y && last->y > base->y);
    for (unsigned scale = 1; scale <= 2; ++scale) compare_paint(v, ref, width, scale);
    assert(!strcmp(sb_view_text(v), "A\xcc\x81" "B"));
    assert(!sb_view_select(v, 0, 3));
    size_t length = 0;
    const char *selected = sb_view_selection(v, &length);
    assert(selected && length == 3 && !memcmp(selected, "A\xcc\x81", 3));
    assert(sb_view_select(v, 0, 1) == -1);
    assert(!sb_view_ax_prepare(v));
    int found = 0;
    for (size_t i = 0; i < sb_view_ax_count(v); ++i) {
        sb_ax_node item;
        assert(!sb_view_ax_at(v, i, &item));
        if (item.role == SB_AX_LINK) {
            assert(!strcmp(item.name, "A\xcc\x81" "B"));
            found = 1;
        }
    }
    assert(found);
    /* Even when the first cluster exceeds the line, its two style runs stay together. */
    assert(!sb_view_layout(v, 1));
    assert(text_run(v, "A")->y == text_run(v, "\xcc\x81")->y);
    assert(!strcmp(sb_view_text(v), "A\xcc\x81" "B"));
    selected = sb_view_selection(v, &length);
    assert(selected && length == 3 && !memcmp(selected, "A\xcc\x81", 3));
    sb_view_destroy(ref);
    sb_view_destroy(v);
    puts("Unicode wrapping tests passed");
    return 0;
}
