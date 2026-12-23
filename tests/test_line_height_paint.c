#include "core/internal.h"
#include <assert.h>
#include <srvr_browser/accessibility.h>
#include <srvr_browser/srvrui.h>
#include <stdio.h>
#include <stdlib.h>

enum { WIDTH = 240, HEIGHT = 160 };

static const sb_command *middle(sb_view *v) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && !strcmp(c->text, "Middle")) return c;
    }
    assert(!"missing link");
    return NULL;
}

static void check_band(sb_view *v, const sb_command *c, int scale, int scroll) {
    struct desk_canvas canvas;
    int stride = WIDTH * scale;
    uint32_t *pixels = calloc((size_t)stride * HEIGHT * scale, sizeof(*pixels));
    assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, WIDTH, HEIGHT, stride, scale));
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, WIDTH, HEIGHT}, scroll));
    int start = (c->y - scroll) * scale, end = start + c->h * scale;
    assert(start > 0 && end < HEIGHT * scale);
    for (int x = c->x * scale; x < (c->x + c->w) * scale; ++x) {
        assert(pixels[(start - 1) * stride + x] == 0xffffff);
        assert(pixels[end * stride + x] == 0xffffff);
    }
    assert(pixels[start * stride + c->x * scale] == 0x205ca8);
    free(pixels);
}

int main(void) {
    const char html[] = "<style>body{font-size:16px;line-height:2}</style>"
                        "<p>First<br><a href='#end'>Middle</a><br>Last</p>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, WIDTH));
    const sb_command *link = middle(v);
    assert(!sb_view_select(v, link->text_offset, link->text_offset + 6));
    sb_ax_handle saved = {0};
    for (int size = 16; size <= 24; size += 8) {
        if (size == 24) assert(!sb_view_set_zoom(v, 150));
        link = middle(v);
        sb_metrics m = v->measure(v->context, size, "Middle");
        int height = m.ascent + m.descent;
        assert(link->h == height && sb_view_height(v) == 6 * size);
        assert(link->y == 2 * size + (2 * size - height) / 2);
        assert(link->link && sb_view_selection_y(v) == link->y);
        assert(!sb_view_link_at(v, link->x, link->y - 1));
        assert(sb_view_link_at(v, link->x, link->y) == link->link);
        assert(!sb_view_link_at(v, link->x, link->y + height));
        assert(!sb_view_ax_prepare(v));
        sb_ax_node node;
        if (!saved.owner) {
            for (size_t i = 0; i < sb_view_ax_count(v); ++i) {
                assert(!sb_view_ax_at(v, i, &node));
                if (node.role == SB_AX_LINK) saved = node.handle;
            }
        }
        assert(saved.owner && !sb_view_ax_get(v, saved, &node));
        assert(!strcmp(node.name, "Middle") && node.x == link->x && node.w == link->w &&
               node.y == link->y && node.h == height);
        check_band(v, link, 1, 0);
        check_band(v, link, 2, 13);
    }
    sb_view_destroy(v);
    puts("Atlas line spacing, selection, links and accessibility passed");
    return 0;
}
