#include "core/internal.h"
#include "core/clip.h"

static const sb_command *field_box(const sb_view *v, size_t target) {
    if (!sb_view_field_value(v, target)) return NULL;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *cmd = &v->layout.commands[i];
        if (cmd->op == SB_FIELD && cmd->node == target) return cmd;
    }
    return NULL;
}

/* Use the same shaped run for painting, hit testing and native text services.
 * Keep the previous horizontal offset while the caret is still visible. A
 * temporary composition can scroll without disturbing the committed value. */
int sb_field_geometry(const sb_view *v, const sb_command *box, sb_command *run,
                      int *anchor_x, int *focus_x) {
    bool focused = box->node == v->focused;
    const sb_field *field = focused && v->composing ? &v->preview : v->doc.nodes[box->node].field;
    sb_metrics m = v->measure(v->context, box->font_size, field->data);
    int64_t height = (int64_t)m.ascent + m.descent;
    if (m.width < 0 || m.ascent < 0 || m.descent < 0 || height > INT_MAX) return -1;
    *run = (sb_command){.op = SB_TEXT, .node = box->node, .text = field->data,
        .w = m.width, .h = (int)height, .font_size = box->font_size, .text_offset = SIZE_MAX};
    int cursor = focused ? sb_text_advance(v, run, field->focus) : 0;
    int anchor = focused && field->anchor != field->focus ?
                 sb_text_advance(v, run, field->anchor) : cursor;
    if (anchor < 0 || cursor < 0) return -1;
    int pad = sb_scaled(&v->layout, 6);
    int room = box->w - 2 * pad - sb_scaled(&v->layout, 1);
    if (room < 0) room = 0;
    int scroll = focused ? v->field_scroll : 0;
    if (scroll > m.width - room) scroll = m.width > room ? m.width - room : 0;
    if (cursor < scroll) scroll = cursor;
    if (cursor - scroll > room) scroll = cursor - room;
    int64_t x = (int64_t)box->x + pad - scroll;
    int64_t y = (int64_t)box->y + (box->h - height) / 2;
    if (x < INT_MIN || x + cursor > INT_MAX || x + anchor > INT_MAX ||
        x + m.width > INT_MAX || y < INT_MIN || y + height > INT_MAX) return -1;
    run->x = (int)x;
    run->y = (int)y;
    *anchor_x = run->x + anchor;
    *focus_x = run->x + cursor;
    return 0;
}

void sb_field_scroll(sb_view *v) {
    const sb_command *box = field_box(v, sb_view_focused(v));
    sb_command run;
    int a, b;
    if (box && !v->composing && !sb_field_geometry(v, box, &run, &a, &b))
        v->field_scroll = (int)((int64_t)box->x + sb_scaled(&v->layout, 6) - run.x);
}

int sb_view_field_cursor(const sb_view *v, int *x, int *y, int *height) {
    const sb_command *box = field_box(v, sb_view_focused(v));
    sb_command run;
    int anchor;
    if (!box || !x || !y || !height || sb_field_geometry(v, box, &run, &anchor, x)) return -1;
    *y = run.y;
    *height = run.h;
    return 0;
}

int sb_view_field_point(sb_view *v, size_t target, int x, int extend) {
    const sb_command *box = field_box(v, target);
    sb_command run;
    int a, b;
    if (!box || v->dispatching || sb_view_focus_y(v, target) < 0 ||
        (extend && target != v->focused)) return -1;
    /* Hit the previously painted prefix before focus scrolls to an old caret. */
    if (target == v->focused) v->composing = false;
    if (sb_field_geometry(v, box, &run, &a, &b)) return -1;
    size_t point = sb_run_caret(v, &run, x);
    if (point == SIZE_MAX || sb_view_focus(v, target)) return -1;
    size_t anchor = extend ? v->doc.nodes[box->node].field->anchor : point;
    return sb_view_field_select(v, anchor, point);
}

int sb_view_field_range_rect(const sb_view *v, size_t target, size_t start, size_t end,
                             int *x, int *y, int *w, int *h) {
    sb_clip_rect stack[130];
    size_t depth = 0;
    if (!v || !x || !y || !w || !h || start > end ||
        !sb_view_field_value(v, target) || (v->composing && v->focused == target)) return -1;
    stack[0] = (sb_clip_rect){0, 0, v->layout.width, v->layout.height};
    for (size_t i = 0; i < sb_paint_limit(&v->layout); ++i) {
        const sb_command *box = sb_paint_at(&v->layout, i);
        if (box->op == SB_PUSH_CLIP) {
            if (depth + 1 >= sizeof stack / sizeof stack[0]) return -1;
            stack[depth + 1] = sb_clip_intersect(stack[depth], sb_clip_bounds(box));
            ++depth;
        } else if (box->op == SB_POP_CLIP) {
            if (!depth) return -1;
            --depth;
        } else if (box->op == SB_FIELD && box->node == target) {
            sb_command run;
            int anchor, focus, first, last;
            sb_clip_rect bounds = sb_clip_intersect(stack[depth], sb_clip_bounds(box));
            if (!sb_clip_visible(bounds) || sb_field_geometry(v, box, &run, &anchor, &focus))
                return -1;
            first = sb_text_advance(v, &run, start);
            last = sb_text_advance(v, &run, end);
            if (first < 0 || last < 0) return -1;
            int pad_x = sb_scaled(&v->layout, 6), pad_y = sb_scaled(&v->layout, 2);
            sb_clip_rect inner = {(int64_t)box->x + pad_x, (int64_t)box->y + pad_y,
                                  (int64_t)box->x + box->w - pad_x,
                                  (int64_t)box->y + box->h - pad_y};
            int lo = first < last ? first : last, hi = first < last ? last : first;
            int caret_width = sb_scaled(&v->layout, 1);
            if (caret_width < 1) caret_width = 1;
            sb_clip_rect range = {(int64_t)run.x + lo, run.y,
                                  (int64_t)run.x + hi + (start == end ? caret_width : 0),
                                  (int64_t)run.y + run.h};
            range = sb_clip_intersect(range, sb_clip_intersect(bounds, inner));
            if (!sb_clip_visible(range)) {
                *x = *y = *w = *h = 0;
                return 0;
            }
            if (range.left < INT_MIN || range.top < INT_MIN || range.right > INT_MAX ||
                range.bottom > INT_MAX || range.right - range.left > INT_MAX ||
                range.bottom - range.top > INT_MAX) return -1;
            *x = (int)range.left; *y = (int)range.top;
            *w = (int)(range.right - range.left); *h = (int)(range.bottom - range.top);
            return 0;
        }
    }
    return -1;
}
