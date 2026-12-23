#include "core/internal.h"
#include "core/clip.h"

#include <limits.h>
#include <stdint.h>

static int add_ancestors(const sb_document *doc, sb_ax_box *boxes, size_t node, sb_clip_rect r) {
    size_t steps = 0;
    for (;;) {
        sb_ax_box *box;
        int64_t right, bottom;
        if (node >= doc->count) return -1;
        box = &boxes[node];
        if (!box->w || !box->h) {
            *box = (sb_ax_box){(int)r.left, (int)r.top, (int)(r.right - r.left),
                               (int)(r.bottom - r.top)};
        } else {
            right = (int64_t)box->x + box->w;
            bottom = (int64_t)box->y + box->h;
            if (box->x < r.left) r.left = box->x;
            if (box->y < r.top) r.top = box->y;
            if (right > r.right) r.right = right;
            if (bottom > r.bottom) r.bottom = bottom;
            *box = (sb_ax_box){(int)r.left, (int)r.top, (int)(r.right - r.left),
                               (int)(r.bottom - r.top)};
        }
        if (!node) return 0;
        if (steps++ >= 129) return -1;
        node = doc->nodes[node].parent;
    }
}
int sb_ax_geometry(const sb_view *v, sb_ax_box *boxes) {
    sb_clip_rect clips[130];
    size_t depth = 0, i;
    if (!v || (v->doc.count && (!boxes || !v->doc.nodes)) ||
        (v->layout.count && !v->layout.commands) || v->layout.width < 0 || v->layout.height < 0)
        return -1;
    clips[0] = (sb_clip_rect){0, 0, v->layout.width, v->layout.height};
    for (i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        sb_clip_rect r;
        size_t node;
        if (c->op == SB_POP_CLIP) {
            if (!depth) return -1;
            --depth;
            continue;
        }
        if (c->node >= v->doc.count || c->w < 0 || c->h < 0) return -1;
        r = sb_clip_intersect(clips[depth], sb_clip_bounds(c));
        if (c->op == SB_PUSH_CLIP) {
            if (depth + 1 >= sizeof clips / sizeof clips[0]) return -1;
            clips[++depth] = r;
            continue;
        }
        if (c->op == SB_FILL) {
            if (!c->link) continue;
            node = c->link;
        } else if (c->op == SB_TEXT || c->op == SB_IMAGE || sb_control_op(c->op)) {
            if (c->op == SB_TEXT && c->text_offset == SIZE_MAX) continue;
            node = c->node;
        } else if (c->op == SB_MARKER) continue;
        else return -1;
        if (node >= v->doc.count) return -1;
        if (!sb_clip_visible(r)) continue;
        /* Every visible intersection lies within the nonnegative int-sized
         * document rectangle, so its union remains representable. */
        if (add_ancestors(&v->doc, boxes, node, r)) return -1;
    }
    return depth ? -1 : 0;
}
