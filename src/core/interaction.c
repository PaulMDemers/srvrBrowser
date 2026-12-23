#include "core/internal.h"
#include "core/clip.h"

#include <stdint.h>

static int anchor(const sb_node *n) {
    return n->tag && !strcmp(n->tag, "a") && n->href != NULL;
}
int sb_index_interactions(sb_layout *layout, const sb_document *doc) {
    sb_clip_rect stack[130];
    size_t depth = 0, i;
    if (doc->count > SIZE_MAX / sizeof(int))
        return sb_fail(layout->arena.view, "interaction index too large");
    layout->target_y = sb_alloc(&layout->arena, doc->count * sizeof(int));
    layout->interactive_y = sb_alloc(&layout->arena, doc->count * sizeof(int));
    if (!layout->target_y || !layout->interactive_y) return -1;
    for (i = 0; i < doc->count; ++i) layout->target_y[i] = layout->interactive_y[i] = -1;
    /* Out-of-flow content can extend below the last normal line. Index
     * its visible ink before fixing the document's scrollable bottom. */
    stack[0] = (sb_clip_rect){0, 0, layout->width, layout->layers ? INT_MAX : layout->height};
    for (i = 0; i < layout->count; ++i) {
        sb_command *c = &layout->commands[i];
        sb_clip_rect area = sb_clip_intersect(stack[depth], sb_clip_bounds(c));
        size_t n, link = 0, steps = 0;
        c->link = 0;
        if (c->op == SB_POP_CLIP) {
            if (!depth) return sb_fail(layout->arena.view, "unbalanced layout clip");
            --depth;
            continue;
        }
        if (c->node >= doc->count) return sb_fail(layout->arena.view, "invalid layout node");
        if (c->op == SB_TEXT) c->fully_clipped = !sb_clip_visible(area);
        if (c->op == SB_PUSH_CLIP) {
            if (depth + 1 >= sizeof stack / sizeof stack[0])
                return sb_fail(layout->arena.view, "interaction clip depth exceeded");
            stack[++depth] = area;
        }
        /* An explicit overflow clip starts at the padding edge. The default
         * content clip also excludes padding. Both target the border box. */
        if (c->op == SB_PUSH_CLIP && layout->target_y[c->node] < 0) {
            int64_t y = (int64_t)c->y - c->clip_inset;
            layout->target_y[c->node] = y < 0 ? 0 : y > INT_MAX ? INT_MAX : (int)y;
        }
        bool control = sb_control_op(c->op);
        if (c->op != SB_TEXT && c->op != SB_FILL && c->op != SB_IMAGE &&
            !control && c->op != SB_MARKER) continue;
        if (c->op != SB_MARKER && sb_clip_visible(area) && area.bottom > layout->height)
            layout->height = (int)area.bottom;
        for (n = c->node; n && steps++ < 129; n = doc->nodes[n].parent) {
            if (n >= doc->count) return sb_fail(layout->arena.view, "invalid layout ancestry");
            if (!doc->nodes[n].style.invisible && !link && !control && anchor(&doc->nodes[n])) link = n;
            if (!doc->nodes[n].style.invisible && sb_clip_visible(area) && layout->interactive_y[n] < 0 &&
                (doc->nodes[n].labeled_control || (control && n == c->node)))
                layout->interactive_y[n] = (int)area.top;
            if (layout->target_y[n] < 0) layout->target_y[n] = c->y < 0 ? 0 : c->y;
        }
        if (n) return sb_fail(layout->arena.view, "interaction ancestry too deep");
        if (c->op != SB_MARKER && sb_clip_visible(area) && link) {
            c->link = link;
            if (layout->interactive_y[link] < 0) layout->interactive_y[link] = (int)area.top;
        }
    }
    if (depth) return sb_fail(layout->arena.view, "unbalanced layout clip");
    return 0;
}
static const sb_command *hit_test(const sb_view *v, int x, int y) {
    sb_clip_rect stack[130];
    size_t depth = 0, i;
    const sb_command *hit = NULL;
    if (!v || !v->layout.interactive_y || x < 0 || y < 0) return 0;
    stack[0] = (sb_clip_rect){0, 0, v->layout.width, v->layout.height};
    for (i = 0; i < sb_paint_limit(&v->layout); ++i) {
        const sb_command *c = sb_paint_at(&v->layout, i);
        if (c->op == SB_PUSH_CLIP) {
            if (depth + 1 >= sizeof stack / sizeof stack[0]) return 0;
            stack[depth + 1] = sb_clip_intersect(stack[depth], sb_clip_bounds(c));
            ++depth;
        } else if (c->op == SB_POP_CLIP) {
            if (!depth) return 0;
            --depth;
        } else if (c->op == SB_FILL || c->op == SB_TEXT || c->op == SB_IMAGE ||
                   sb_control_op(c->op)) {
            sb_clip_rect r = sb_clip_intersect(stack[depth], sb_clip_bounds(c));
            if ((int64_t)x >= r.left && (int64_t)x < r.right &&
                (int64_t)y >= r.top && (int64_t)y < r.bottom) hit = c;
        }
    }
    return hit;
}
size_t sb_view_link_at(const sb_view *v, int x, int y) {
    const sb_command *c = hit_test(v, x, y);
    return c ? c->link : 0;
}
const char *sb_view_link_href(const sb_view *v, size_t link) {
    return v && link && link < v->doc.count && anchor(&v->doc.nodes[link])
        ? v->doc.nodes[link].href : NULL;
}
int sb_view_checked(const sb_view *v, size_t target) {
    if (!v || !target || target >= v->doc.count || !v->doc.nodes[target].checkbox) return -1;
    return v->doc.nodes[target].checked;
}
static size_t focusable(const sb_view *v, size_t target) {
    if (!v || !target || target >= v->doc.count || !v->layout.interactive_y ||
        v->layout.interactive_y[target] < 0) return 0;
    const sb_node *n = &v->doc.nodes[target];
    if (n->labeled_control) {
        target = n->labeled_control;
        if (target >= v->doc.count || v->layout.interactive_y[target] < 0) return 0;
        n = &v->doc.nodes[target];
    }
    return (anchor(n) || (sb_control_node(n) && !n->disabled)) ? target : 0;
}
size_t sb_view_target_at(const sb_view *v, int x, int y) {
    const sb_command *c = hit_test(v, x, y);
    if (!c || c->link) return c ? c->link : 0;
    /* An interactive descendant of a label owns its click. Never turn a
     * disabled control or a nested link into a second label activation. */
    for (size_t i = c->node; i && i < v->doc.count; i = v->doc.nodes[i].parent) {
        const sb_node *n = &v->doc.nodes[i];
        if (sb_control_node(n) || n->labeled_control) return focusable(v, i) ? i : 0;
    }
    return 0;
}
int sb_view_control_box(const sb_view *v, size_t target, int *x, int *y, int *width, int *height) {
    if (!v || !target || target >= v->doc.count || !v->layout.commands ||
        !v->layout.interactive_y || v->layout.interactive_y[target] < 0 ||
        !x || !y || !width || !height) return -1;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->node == target &&
            sb_control_op(c->op)) {
            *x = c->x; *y = c->y; *width = c->w; *height = c->h;
            return 0;
        }
    }
    return -1;
}
size_t sb_view_focused(const sb_view *v) { return v ? v->focused : 0; }
size_t sb_view_focused_link(const sb_view *v) {
    return v && sb_view_link_href(v, v->focused) ? v->focused : 0;
}
int sb_view_focus(sb_view *v, size_t target) {
    if (!v || v->dispatching) return -1;
    size_t focus = focusable(v, target);
    if (target && !focus) return -1;
    sb_change_focus(v, focus);
    return 0;
}
int sb_view_focus_link(sb_view *v, size_t link) {
    if (link && !sb_view_link_href(v, link)) return -1;
    return sb_view_focus(v, link);
}
size_t sb_view_focus_next(sb_view *v, int reverse) {
    size_t i, count, start;
    if (!v || v->dispatching || !v->layout.interactive_y || v->doc.count <= 1) return 0;
    count = v->doc.count - 1;
    start = v->focused && v->focused <= count ? v->focused : (reverse ? 1 : count);
    for (i = 0; i < count; ++i) {
        start = reverse ? (start == 1 ? count : start - 1) : (start == count ? 1 : start + 1);
        if (focusable(v, start) == start) {
            sb_change_focus(v, start);
            return start;
        }
    }
    sb_change_focus(v, 0);
    return 0;
}
int sb_view_focus_y(const sb_view *v, size_t target) {
    size_t focus = focusable(v, target);
    return focus ? v->layout.interactive_y[focus] : -1;
}
int sb_view_link_y(const sb_view *v, size_t link) {
    return sb_view_link_href(v, link) ? sb_view_focus_y(v, link) : -1;
}
static int hex(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static unsigned char decoded(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    if (*s == '%' && s[1] && s[2] && hex(s[1]) >= 0 && hex(s[2]) >= 0) {
        *p += 3;
        return (unsigned char)(hex(s[1]) * 16 + hex(s[2]));
    }
    ++*p;
    return *s;
}
static int equal_decoded(const char *a, const char *b) {
    while (*a && *b) if (decoded(&a) != (unsigned char)*b++) return 0;
    return !*a && !*b;
}
int sb_view_fragment_y(const sb_view *v, const char *href) {
    size_t i;
    const char *p;
    const char *fragment;
    if (!v || !href || href[0] != '#' || !v->layout.target_y) return -1;
    fragment = href + 1;
    if (!*fragment) return 0;
    p = fragment;
    while (*p) if (!decoded(&p)) return -1;
    for (i = 0; i < v->doc.count; ++i) {
        const sb_node *n = &v->doc.nodes[i];
        const char *id = n->id;
        if (id && *id && equal_decoded(fragment, id))
            return v->layout.target_y[i];
    }
    for (i = 0; i < v->doc.count; ++i) {
        const sb_node *n = &v->doc.nodes[i];
        if (n->tag && !strcmp(n->tag, "a") && n->name && *n->name &&
            equal_decoded(fragment, n->name))
            return v->layout.target_y[i];
    }
    p = fragment;
    {
        const char *top = "top";
        int matches = 1;
        while (*p && *top) {
            unsigned char c = decoded(&p);
            if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
            if (c != (unsigned char)*top++) { matches = 0; break; }
        }
        if (matches && !*p && !*top) return 0;
    }
    return -1;
}
