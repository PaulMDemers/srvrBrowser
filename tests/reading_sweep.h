#ifndef SB_READING_SWEEP_H
#define SB_READING_SWEEP_H
#include "core/internal.h"
#include <assert.h>
#include <stdio.h>

/* Check clip edges at every width, including widths between the fixtures.
 * The layout clips whole document boxes, independent of viewport height. */
static void sweep_reading_page(sb_view *v, const char *text, const char *phrase) {
    size_t focused = sb_view_focused(v);
    int checked = sb_view_checked(v, focused);
    assert(!sb_view_ax_prepare(v));
    sb_ax_node root;
    assert(!sb_view_ax_at(v, 0, &root) && root.role == SB_AX_DOCUMENT);
    sb_ax_handle initial = root.handle;
    if (focused) {
        for (size_t i = 1; i < sb_view_ax_count(v); ++i) {
            sb_ax_node item;
            assert(!sb_view_ax_at(v, i, &item));
            if (item.focused) initial = item.handle;
        }
        assert(initial.node == focused);
    }
    static const int zooms[] = {50, 67, 75, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300};
    for (size_t z = 0; z < sizeof(zooms) / sizeof(zooms[0]); ++z) {
        assert(!sb_view_set_zoom(v, zooms[z]));
        for (int width = 320; width <= 800; ++width) {
            assert(!sb_view_layout(v, width) && !sb_view_ax_prepare(v));
            size_t used = v->used;
            assert(!sb_view_ax_prepare(v) && v->used == used);
            sb_ax_node item;
            assert(!sb_view_ax_get(v, initial, &item));
            if (focused) assert(item.focused && (item.actions & SB_AX_FOCUS));
            for (size_t i = 0; i < sb_view_ax_count(v); ++i) {
                assert(!sb_view_ax_at(v, i, &item));
                assert(item.handle.document == root.handle.document && item.name && item.value);
                assert(item.x >= 0 && item.y >= 0 && item.w > 0 && item.h > 0);
                assert(item.w <= width - item.x && item.h <= sb_view_height(v) - item.y);
                assert(item.enabled || !item.actions);
                if (item.role == SB_AX_FIELD || item.role == SB_AX_SELECT ||
                    item.role == SB_AX_BUTTON || item.role == SB_AX_CHECKBOX)
                    assert(*item.name);
            }
            int left[130] = {0}, right[130] = {width}, depth = 0;
            for (size_t i = 0; i < v->layout.count; ++i) {
                const sb_command *c = &v->layout.commands[i];
                if (c->op == SB_PUSH_CLIP) {
                    assert(c->x >= left[depth] && c->x + c->w <= right[depth]);
                    assert(++depth < 130);
                    left[depth] = c->x;
                    right[depth] = c->x + c->w;
                } else if (c->op == SB_POP_CLIP) {
                    assert(depth > 0);
                    --depth;
                } else if (c->op == SB_TEXT || sb_control_op(c->op)) {
                    if (c->op != SB_TEXT) assert(v->layout.interactive_y[c->node] >= 0);
                    if (c->fully_clipped || c->x < left[depth] || c->x + c->w > right[depth]) {
                        fprintf(stderr, "%s at %dpx, %d%% clips '%s'\n",
                                sb_view_title(v), width, zooms[z], c->text ? c->text : "control");
                        assert(0);
                    }
                }
            }
            assert(!depth && v->parses == 1 && !strcmp(sb_view_text(v), text));
            assert(sb_view_focused(v) == focused && sb_view_checked(v, focused) == checked);
            size_t length;
            const char *selected = sb_view_selection(v, &length);
            assert(selected && length == strlen(phrase) && !memcmp(selected, phrase, length));
            assert(sb_view_selection_y(v) >= 0);
        }
    }
    printf("%s passed 320..800 at all 13 zoom steps\n", sb_view_title(v));
}

#endif
