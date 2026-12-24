#include "core/internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* A word is kept as styled fragments until its total width is known. This is
 * necessary because a word may cross any number of inline element boundaries. */
typedef struct fragment fragment;
typedef struct inline_strut inline_strut;
struct inline_strut {
    inline_strut *parent;
    size_t node;
    int above, below;
    bool has_explicit, cached;
};
typedef struct {
    int width, height, edge_x, edge_y;
    int box_width, box_height, left, top;
    bool checkbox, field, choice, button;
    sb_command *commands;
    size_t count;
} inline_image;
struct fragment {
    fragment *next;
    char *text;
    size_t node;
    sb_metrics metrics;
    int x;
    int inline_above, inline_below;
    inline_image *image;
};
typedef struct {
    int x, y, width, height, natural_height, raw_height;
    int top_positive, top_negative, collapse_overflow;
    size_t fill, clip, border_first;
    int baseline;
} block_geometry;
/* A float is placed no higher than any previous float. On each side the
 * newest intersecting margin edge is the most restrictive one. Older
 * entries may still matter above this float, or below a shorter float. */
typedef struct float_edge float_edge;
struct float_edge {
    int top, bottom, edge;
    float_edge *previous, *below;
};
typedef struct {
    float_edge *left, *right;
    int last_top, left_bottom, right_bottom;
    size_t count;
} float_context;
typedef struct { int left, right, next; } float_space;

typedef struct {
    size_t node, source;
    int order;
} ordered_item;
typedef struct positioned positioned;
typedef struct pending_clip { size_t index; struct pending_clip *next; } pending_clip;
typedef struct {
    size_t node;
    int width, forced_width, gutter;
    const char *marker;
    pending_clip *clips;
} pending_height;
struct positioned {
    sb_layer *layer;
    pending_height *pending;
    block_geometry box;
    const sb_style *style;
    int static_x, static_y;
    positioned *next;
};
typedef struct flow flow;
struct flow {
    sb_layout *layout;
    const sb_document *doc;
    int x, width, y;
    /* Keep both extrema until the next adjacent block and any leading
     * descendants have contributed to the same adjoining margin set. */
    int sibling_end, sibling_positive, sibling_negative, sibling_ink_bottom, collapse_overflow;
    int top_positive, top_negative;
    bool sibling_pending, joining_sibling;
    int indent, first_width;
    int row_gap, column_gap;
    sb_paint_edges edges;
    bool first_line;
    size_t block, adjoining_child, adjoining_end;
    int strut_ascent, strut_descent, last_baseline;
    bool has_baseline, first_item_baseline, last_item_baseline, item_from_bottom, ratio_height;
    size_t item_clip;
    int item_offset;
    fragment *line, *line_last, *word, *word_last;
    int line_width, word_width, ascent, descent, top_height, bottom_height;
    bool pending_space, space_nowrap, space_after_word;
    size_t space_node;
    int space_above, space_below;
    bool prefix_space, prefix_nowrap;
    size_t prefix_node;
    int prefix_above, prefix_below;
    inline_strut *inline_top;
    int previous_class;
    bool join_pending, word_has_cjk;
    int padding_x, padding_y, padding_width, vertical_edges, forced_height, raw_height;
    int height_basis; /* Containing block height for this box, -1 if indefinite. */
    int child_height; /* Definite content height available to children, or -1. */
    size_t clip;
    positioned *absolute;
    flow *containing, *parent;
    float_context *floats;
    ordered_item *items;
    size_t item_count, absolute_cursor, layer_sequence;
};

static int error(sb_layout *l, const char *message) {
    return sb_fail(l->arena.view, message);
}
static int add(sb_layout *l, int a, int b, int *out) {
    int64_t v = (int64_t)a + b;
    if (v < 0 || v > INT_MAX) return error(l, "layout coordinate overflow");
    *out = (int)v;
    return 0;
}
static int resolved_size(sb_layout *, int, int, int *);
static int64_t size_exact(const sb_layout *, int, int, bool);
static int64_t signed_length_exact(const sb_layout *, int, int);
static int signed_coordinate(sb_layout *, int64_t, int *);
/* Half-pixel ties snap toward the greater physical coordinate. */
static int64_t snap_length(int64_t n, bool far) {
    return n >= 0 ? (n + (far ? 4999 : 5000)) / 10000
                  : (n - (far ? 5000 : 4999)) / 10000;
}
static void border_edges(const sb_layout *l, const sb_style *style, int edges[4]) {
    for (unsigned i = 0; i < 4; ++i) edges[i] = sb_scaled(l, sb_border_width(style, i));
}
/* Padding percentages resolve against the containing inline size. */
static int box_edges(sb_layout *l, const sb_style *style, int basis, int padding[4],
                     int *horizontal, int *vertical) {
    int border[4], border_width, border_height;
    if (style->border < 0) return error(l, "invalid box dimensions");
    border_edges(l, style, border);
    /* Resolve top and left first. When padding grows the box, carry
     * their fractional parts into the bottom and right edges. */
    static const unsigned sides[] = {0, 3, 2, 1};
    int64_t residual[2] = {0};
    for (unsigned j = 0; j < 4; ++j) {
        unsigned i = sides[j];
        if (style->padding[i] <= -SB_CALC_BASE && style->padding[i] != INT_MIN) {
            int64_t n = size_exact(l, style->padding[i], basis, false);
            if (n < 0) return error(l, "invalid box dimensions");
            bool grows = (i & 1u) ? style->width && !style->border_box : !style->height || !style->border_box;
            if (grows) n += residual[i & 1u];
            if (signed_coordinate(l, snap_length(n, !grows && j >= 2), &padding[i])) return -1;
            residual[i & 1u] = n - (int64_t)padding[i] * 10000;
            continue;
        }
        if (style->padding[i] < -1000 && style->padding[i] != INT_MIN)
            return error(l, "invalid box dimensions");
        if (resolved_size(l, style->padding[i], basis, &padding[i])) return -1;
    }
    if (add(l, border[1], border[3], &border_width) ||
        add(l, border[0], border[2], &border_height) ||
        add(l, padding[1], padding[3], horizontal) ||
        add(l, *horizontal, border_width, horizontal) ||
        add(l, padding[0], padding[2], vertical) ||
        add(l, *vertical, border_height, vertical)) return -1;
    return 0;
}
static int signed_coordinate(sb_layout *l, int64_t value, int *out) {
    if (value < INT_MIN || value > INT_MAX)
        return error(l, "layout coordinate overflow");
    *out = (int)value;
    return 0;
}
/* All four percentage margins use the containing inline size, including
 * vertical margins in a flex column. Do not zoom an already scaled basis. */
static int box_margins(sb_layout *l, const sb_style *s, int basis, int out[4]) {
    for (unsigned side = 0; side < 4; ++side) {
        int value = s->margin[side];
        if (s->margin_percent & (1u << side)) {
            if (value <= -SB_CALC_BASE) {
                int64_t n = signed_length_exact(l, value, basis);
                if (signed_coordinate(l, snap_length(n, side == 1), &out[side])) return -1;
            } else if (signed_coordinate(l, (int64_t)basis * value / 100, &out[side])) return -1;
        } else if (value == SB_MARGIN_AUTO) out[side] = 0;
        else out[side] = value < 0 ? -sb_scaled(l, -value) : sb_scaled(l, value);
    }
    return 0;
}
static int nonnegative_size(sb_layout *l, int64_t size, int *out) {
    return signed_coordinate(l, size > 0 ? size : 0, out);
}
/* The fragment keeps its natural glyph metrics; these are its line-box
 * contributions above and below the common baseline. */
static int line_extents(sb_layout *l, const sb_style *style, const sb_metrics *metrics,
                        int *above, int *below) {
    int64_t natural = (int64_t)metrics->ascent + metrics->descent;
    int64_t height = natural, leading, a, d;
    if (style->line_kind != SB_LINE_NORMAL) {
        int64_t scale, divisor;
        if (style->line_height < 0) return error(l, "invalid line height");
        if (style->line_kind == SB_LINE_NUMBER) {
            scale = sb_scaled(l, style->font_size);
            divisor = 1000;
        } else if (style->line_kind == SB_LINE_LENGTH) {
            scale = l->zoom ? l->zoom : 100;
            divisor = 100000;
        } else return error(l, "invalid line height");
        if (scale < 0 || (scale && style->line_height > (INT64_MAX - divisor / 2) / scale))
            return error(l, "line height overflow");
        height = ((int64_t)style->line_height * scale + divisor / 2) / divisor;
        if (height > INT_MAX) return error(l, "line height overflow");
    }
    leading = height - natural;
    a = (int64_t)metrics->ascent + leading / 2;
    d = (int64_t)metrics->descent + leading - leading / 2;
    if (signed_coordinate(l, a, above) || signed_coordinate(l, d, below)) return -1;
    return 0;
}
static int measure_effective(sb_layout *l, int size, const char *text, sb_metrics *m) {
    *m = l->arena.view->measure(l->arena.view->context, size, text);
    if (m->width < 0 || m->ascent < 0 || m->descent < 0 ||
        (int64_t)m->ascent + m->descent > INT_MAX)
        return error(l, "invalid text metrics");
    return 0;
}
static int measure(sb_layout *l, int size, const char *text, sb_metrics *m) {
    return measure_effective(l, sb_scaled(l, size), text, m);
}
/* All callers constrain content sizes. Convert border-box limits once,
 * flooring at zero. A conflicting minimum takes precedence over the cap. */
typedef struct { int min, max; } bounds;
static int content_limit(int value, int edges) {
    return value > edges ? value - edges : 0;
}
static int constrained(int value, bounds limits) {
    if (value > limits.max) value = limits.max;
    return value < limits.min ? limits.min : value;
}
/* Resolve percentage-bearing offsets in 1/10000px. Only the absolute
 * component needs zoom. Preserve both terms until final edge snapping. */
static int64_t signed_length_exact(const sb_layout *l, int value, int basis) {
    if (value > -SB_CALC_BASE) return (int64_t)basis * value;
    return sb_signed_calc_exact(value, basis, l->zoom);
}
/* The percentage basis is already zoomed. Round the physical edge,
 * so a half pixel moves toward the greater coordinate even for right
 * and bottom insets, whose values are subtracted from that coordinate. */
static int scaled_inset(sb_layout *l, const sb_style *s, unsigned side, int basis, int *result) {
    int value = s->inset[side];
    if (s->inset_percent & (1u << side)) {
        int64_t n = signed_length_exact(l, value, basis);
        bool far = side == 1 || side == 2;
        return signed_coordinate(l, snap_length(n, far), result);
    }
    int64_t zoom = l->zoom ? l->zoom : 100;
    int64_t magnitude = value < 0 ? -(int64_t)value : value;
    int64_t scaled = (magnitude * zoom + 50) / 100;
    if (value < 0) scaled = -scaled;
    if (scaled < INT_MIN || scaled > INT_MAX) return error(l, "position offset overflow");
    *result = (int)scaled;
    return 0;
}
static bool percent_height(int value) {
    return value < 0 && value != INT_MIN;
}
static bool has_height(int value, int basis) {
    return value && (basis >= 0 || !percent_height(value));
}
/* Positions here use 1/20000px so a midpoint of two percentage
 * offsets stays exact. Snap a tie toward the greater coordinate. */
static int64_t snap_edge(int64_t value) {
    return (value + (value >= 0 ? 10000 : -9999)) / 20000;
}
/* The percentage basis is already zoomed. Snap both physical edges
 * independently: 50% of 55px paints 28px at the start, 27px at the end.
 * Integer margins move both edges equally and leave the span intact. */
static int percentage_span(sb_layout *l, const sb_style *s, bool vertical, int64_t size,
                           int basis, int edges, int *out) {
    if (basis < 0 || size < 0) return error(l, "invalid percentage size");
    unsigned near = vertical ? 0 : 3, far = vertical ? 2 : 1;
    unsigned mask = s->position == SB_ABSOLUTE ? s->inset_mask : 0;
    bool first = mask & (1u << near), last = mask & (1u << far);
    int64_t start = 0, end = (int64_t)basis * 10000;
    for (unsigned side = 0; side < 2; ++side) {
        unsigned i = side ? far : near;
        if (!(mask & (1u << i))) continue;
        int64_t inset;
        if (s->inset_percent & (1u << i)) inset = signed_length_exact(l, s->inset[i], basis);
        else {
            int px;
            if (scaled_inset(l, s, i, basis, &px)) return -1;
            inset = (int64_t)px * 10000;
        }
        if (side) end -= inset;
        else start = inset;
    }
    if (first && last && end < start) end = start;
    bool center = first && last && s->margin[near] == SB_MARGIN_AUTO && s->margin[far] == SB_MARGIN_AUTO;
    bool trailing = last && (!first || s->margin[near] == SB_MARGIN_AUTO);
    if (!vertical && s->position != SB_ABSOLUTE) {
        center = !s->float_side && s->margin[3] == SB_MARGIN_AUTO && s->margin[1] == SB_MARGIN_AUTO;
        trailing = s->float_side == SB_FLOAT_RIGHT || (!s->float_side && s->margin[3] == SB_MARGIN_AUTO);
    }
    int64_t origin = 2 * start;
    if (center) {
        int64_t spare = end - start - size - (s->border_box ? 0 : (int64_t)edges * 10000);
        if (vertical || spare > 0) origin += spare;
    } else if (trailing) origin = 2 * (end - size);
    return signed_coordinate(l, snap_edge(origin + 2 * size) - snap_edge(origin), out);
}
static int width_hundredths(int value) {
    return value < -1000 ? -value - 1000 : -value * 100;
}
/* Return ten-thousandths of a device pixel, including the zoomed
 * absolute term. Clamp before snapping or distributing flex remainders. */
static int64_t size_exact(const sb_layout *l, int value, int basis, bool vertical) {
    if (value > -SB_CALC_BASE) {
        int percent = vertical ? -value - 1 : width_hundredths(value);
        return percent <= 100000 ? (int64_t)basis * percent : -1;
    }
    int encoded = -(value + SB_CALC_BASE);
    int percent = encoded / (2 * SB_CALC_PX) - SB_CALC_PERCENT;
    int pixels = encoded % (2 * SB_CALC_PX) - SB_CALC_PX;
    if (percent > SB_CALC_PERCENT) return -1;
    int64_t total = (int64_t)basis * percent + (int64_t)pixels * (l->zoom ? l->zoom : 100) * 100;
    return total > 0 ? total : 0;
}
/* Keep 0% distinct from a definite zero length until the containing
 * height is known. */
static int resolved_height(sb_layout *l, const sb_style *s, int value, int basis, int edges, int *out) {
    if (percent_height(value))
        return percentage_span(l, s, true, size_exact(l, value, basis, true), basis, edges, out);
    *out = value == INT_MIN ? 0 : sb_scaled(l, value);
    return 0;
}
/* Measure character widths at the effective font size. An inherited
 * width or min-width in ch keeps the original font size. */
static int measure_width(sb_layout *l, const sb_style *s, int value, int available,
                         int edges, int font_size, int *out) {
    if (value < 0 && value != INT_MIN)
        return percentage_span(l, s, false, size_exact(l, value, available, false), available, edges, out);
    if (value < SB_WIDTH_CH || value >= SB_WIDTH_CH + 0x10000000)
        return resolved_size(l, value, available, out);
    sb_metrics zero;
    if (measure(l, font_size, "0", &zero)) return -1;
    int64_t width = ((int64_t)(value - SB_WIDTH_CH) * zero.width + 50) / 100;
    if (width > INT_MAX) return error(l, "layout coordinate overflow");
    *out = (int)width;
    return 0;
}
static int resolved_width(sb_layout *l, const sb_style *s, int value, int basis, int edges, int *out) {
    int font = s->width_font ? s->width_font : s->font_size;
    return measure_width(l, s, value, basis, edges, font, out);
}
static int width_bounds(sb_layout *l, const sb_style *s, int basis, int edges, bounds *out) {
    *out = (bounds){0, INT_MAX};
    if (s->max_width) {
        if (measure_width(l, s, s->max_width, basis, edges, s->font_size, &out->max)) return -1;
        if (s->border_box) out->max = content_limit(out->max, edges);
    }
    if (s->min_width) {
        int font = s->min_width_font ? s->min_width_font : s->font_size;
        if (measure_width(l, s, s->min_width, basis, edges, font, &out->min)) return -1;
        if (s->border_box) out->min = content_limit(out->min, edges);
    }
    return 0;
}
static int height_bounds(sb_layout *l, const sb_style *s, int basis, int edges, bounds *out) {
    *out = (bounds){0, INT_MAX};
    if (has_height(s->max_height, basis)) {
        if (resolved_height(l, s, s->max_height, basis, edges, &out->max)) return -1;
        if (s->border_box) out->max = content_limit(out->max, edges);
    }
    /* A cyclic percentage in a minimum contributes zero, retaining the
     * absolute part of a calculated minimum in an auto-height container. */
    if (s->min_height) {
        if (resolved_height(l, s, s->min_height, basis < 0 ? 0 : basis, edges, &out->min)) return -1;
        if (s->border_box) out->min = content_limit(out->min, edges);
    }
    return 0;
}
/* Cache each inline ancestor's cumulative strut only when line-height is
 * relevant. The stack lives across children(), while pending words snapshot it. */
static int inline_extents(flow *f, inline_strut *s) {
    sb_metrics m;
    int above, below;
    if (!s || s->cached) return 0;
    if (inline_extents(f, s->parent) ||
        measure(f->layout, f->doc->nodes[s->node].style.font_size, "", &m) ||
        line_extents(f->layout, &f->doc->nodes[s->node].style, &m, &above, &below)) return -1;
    if (s->parent) {
        if (s->parent->above > above) above = s->parent->above;
        if (s->parent->below > below) below = s->parent->below;
    }
    s->above = above; s->below = below; s->cached = true;
    return 0;
}
static int snapshot_inline(flow *f, bool relevant, int *above, int *below) {
    *above = f->strut_ascent; *below = f->strut_descent;
    relevant = relevant || f->doc->nodes[f->block].style.line_kind != SB_LINE_NORMAL;
    if (!f->inline_top || (!relevant && !f->inline_top->has_explicit)) return 0;
    if (inline_extents(f, f->inline_top)) return -1;
    if (f->inline_top->above > *above) *above = f->inline_top->above;
    if (f->inline_top->below > *below) *below = f->inline_top->below;
    return 0;
}
static void merge_inline(flow *f, int above, int below) {
    if (above > f->ascent) f->ascent = above;
    if (below > f->descent) f->descent = below;
}
/* A hard break contributes its own font strut as well as its ancestors. */
static int break_extents(flow *f, size_t node, int *above, int *below) {
    const sb_style *style = &f->doc->nodes[node].style;
    int ia, id;
    bool relevant = style->line_kind != SB_LINE_NORMAL ||
                    f->doc->nodes[f->block].style.line_kind != SB_LINE_NORMAL ||
                    (f->inline_top && f->inline_top->has_explicit);
    *above = f->strut_ascent; *below = f->strut_descent;
    if (!relevant) return 0;
    sb_metrics m;
    int a, d;
    if (measure(f->layout, style->font_size, "", &m) ||
        line_extents(f->layout, style, &m, &a, &d) ||
        snapshot_inline(f, true, &ia, &id)) return -1;
    if (a > *above) *above = a;
    if (d > *below) *below = d;
    if (ia > *above) *above = ia;
    if (id > *below) *below = id;
    return 0;
}
static int emit_rect(sb_layout *l, sb_op op, int x, int y, int w, int h,
                     uint32_t color, size_t node) {
    sb_command *c = sb_emit(l, op);
    if (!c) return -1;
    c->x = x; c->y = y; c->w = w; c->h = h;
    c->color = color; c->node = node;
    return 0;
}
static int emit_background(sb_layout *l, const sb_style *style, size_t node,
                           int x, int y, int w, int h) {
    if (emit_rect(l, SB_FILL, x, y, w, h, style->background, node)) return -1;
    sb_command *fill = &l->commands[l->count - 1];
    fill->gradient_fill = style->gradient.count != 0;
    fill->transparency = style->has_background ? style->background_transparency : 255;
    return 0;
}
/* Restrict just the background, never the clip used for descendants and
 * interaction. Both boxes and the insets have already been bounds checked. */
static void clip_background(sb_command *fill, const sb_style *style, const int border[4],
                            int x, int y, int width, int height) {
    struct box { int x, y, w, h; };
    const struct box boxes[] = {
        [SB_BACKGROUND_BORDER] = {fill->x, fill->y, fill->w, fill->h},
        [SB_BACKGROUND_PADDING] = {fill->x + border[3], fill->y + border[0],
                                   fill->w - border[1] - border[3], fill->h - border[0] - border[2]},
        [SB_BACKGROUND_CONTENT] = {x, y, width, height}
    };
    struct box clip = boxes[style->background_clip];
    if (fill->gradient_fill) {
        /* Position and clip independently. Relative geometry follows later
         * translations and cross-axis stretching. */
        struct box area = boxes[style->background_origin];
        fill->gradient.x = area.x - clip.x;
        fill->gradient.y = area.y - clip.y;
        fill->gradient.extra_w = area.w - clip.w;
        fill->gradient.extra_h = area.h - clip.h;
    }
    fill->x = clip.x; fill->y = clip.y;
    fill->w = clip.w; fill->h = clip.h;
}

/* Reserve consecutive clockwise edges before emitting children. The final
 * block height can depend on them. Fully transparent borders still size boxes. */
static int reserve_border(sb_layout *l, const sb_style *style, size_t node,
                          int x, int y, size_t *first) {
    *first = SIZE_MAX;
    bool visible = false;
    for (unsigned i = 0; i < 4; ++i)
        if (sb_border_width(style, i) && (sb_border_paint(style, i) >> 24) != 255) visible = true;
    if (!visible) return 0;
    *first = l->count;
    for (unsigned i = 0; i < 4; ++i) {
        uint32_t color = sb_border_paint(style, i);
        if (emit_rect(l, SB_FILL, x, y, 0, 0, color & UINT32_C(0xffffff), node)) return -1;
        l->commands[*first + i].transparency = (uint8_t)(color >> 24);
        if ((i == 0 || i == 2) && style->border_sides &&
            ((sb_border_width(style, 3) && sb_border_paint(style, 3) != color) ||
             (sb_border_width(style, 1) && sb_border_paint(style, 1) != color)))
            l->commands[*first + i].border_join = i == 0 ? 1 : 2;
    }
    return 0;
}

/* Top and bottom own the corners. Overlapping side rectangles would apply a
 * translucent border twice there, especially on an empty or stretched box. */
static int finish_border(sb_layout *l, size_t first, int width, int height, const int b[4]) {
    if (first == SIZE_MAX) return 0;
    sb_command *side = &l->commands[first];
    int right, middle, lower;
    if (width < b[3] || width - b[3] < b[1] || height < b[0] || height - b[0] < b[2])
        return error(l, "invalid border dimensions");
    if (signed_coordinate(l, (int64_t)side->x + width - b[1], &right) ||
        signed_coordinate(l, (int64_t)side->y + b[0], &middle) ||
        signed_coordinate(l, (int64_t)side->y + height - b[2], &lower)) return -1;
    side[0].w = side[2].w = width;
    side[0].h = b[0]; side[2].h = b[2];
    side[1].w = b[1]; side[3].w = b[3];
    side[1].h = side[3].h = height - b[0] - b[2];
    side[1].x = right;
    side[1].y = side[3].y = middle;
    side[2].y = lower;
    return 0;
}
static int translate_commands(sb_layout *, size_t, size_t, int64_t, int64_t);
static int paint_fragment(flow *f, fragment *p, int line_y, int ascent, int offset) {
    const sb_node *n = &f->doc->nodes[p->node];
    int x, top, height, edge;
    size_t ancestors[129], count = 0, i, parent = p->node;
    if (signed_coordinate(f->layout, (int64_t)f->x + (f->first_line ? f->indent : 0) +
                          offset + p->x, &x) ||
        signed_coordinate(f->layout, (int64_t)line_y + ascent - p->metrics.ascent, &top) ||
        add(f->layout, p->metrics.ascent, p->metrics.descent, &height) ||
        signed_coordinate(f->layout, (int64_t)x + p->metrics.width, &edge) ||
        signed_coordinate(f->layout, (int64_t)top + height, &edge)) return -1;
    while (parent != f->block && parent != 0) {
        const sb_node *a = &f->doc->nodes[parent];
        if (a->tag && a->style.display == SB_INLINE && sb_paints_background(&a->style) &&
            f->layout->canvas_source != parent + 1 && !(p->image && parent == p->node)) {
            if (count == sizeof ancestors / sizeof ancestors[0])
                return error(f->layout, "layout depth limit exceeded");
            ancestors[count++] = parent;
        }
        parent = a->parent;
    }
    for (i = count; i > 0; --i) {
        size_t index = ancestors[i - 1];
        if (emit_background(f->layout, &f->doc->nodes[index].style, index,
                            x, top, p->metrics.width, height)) return -1;
    }
    if (p->image) {
        int bx, by, ix, iy;
        int b[4];
        border_edges(f->layout, &n->style, b);
        if (signed_coordinate(f->layout, (int64_t)x + p->image->left, &bx) ||
            signed_coordinate(f->layout, (int64_t)top + p->image->top, &by) ||
            signed_coordinate(f->layout, (int64_t)bx + p->image->edge_x, &ix) ||
            signed_coordinate(f->layout, (int64_t)by + p->image->edge_y, &iy)) return -1;
        /* Preserve the border box as a hit area even for transparent or clipped paint. */
        if (n->style.display == SB_INLINE_BLOCK &&
            (!sb_paints_background(&n->style) || n->style.background_clip != SB_BACKGROUND_BORDER)) {
            if (emit_rect(f->layout, SB_FILL, bx, by, p->image->box_width, p->image->box_height,
                          0, p->node)) return -1;
            f->layout->commands[f->layout->count - 1].transparency = 255;
        }
        if (p->image->commands) {
            size_t first = f->layout->count;
            for (size_t j = 0; j < p->image->count; ++j) {
                const sb_command *source = &p->image->commands[j];
                sb_command *dest = sb_emit(f->layout, source->op);
                if (!dest) return -1;
                *dest = *source;
            }
            return translate_commands(f->layout, first, f->layout->count, x, top);
        }
        if (sb_paints_background(&n->style) && f->layout->canvas_source != p->node + 1) {
            size_t fill = f->layout->count;
            if (emit_background(f->layout, &n->style, p->node,
                                bx, by, p->image->box_width, p->image->box_height)) return -1;
            clip_background(&f->layout->commands[fill], &n->style, b,
                            ix, iy, p->image->width, p->image->height);
        }
        if (n->style.border) {
            size_t first;
            if (reserve_border(f->layout, &n->style, p->node, bx, by, &first) ||
                finish_border(f->layout, first, p->image->box_width, p->image->box_height, b)) return -1;
        }
        if (n->style.display == SB_INLINE_BLOCK) return 0;
        if (p->image->field || p->image->choice || p->image->button) {
            sb_op op = p->image->button ? SB_BUTTON : p->image->choice ? SB_CHOICE : SB_FIELD;
            sb_command *c = sb_emit(f->layout, op);
            if (!c) return -1;
            c->x = ix; c->y = iy; c->w = p->image->width; c->h = p->image->height;
            c->font_size = sb_scaled(f->layout, n->style.font_size); c->node = p->node;
            return 0;
        }
        return emit_rect(f->layout, p->image->checkbox ? SB_CHECKBOX : SB_IMAGE,
                         ix, iy, p->image->width, p->image->height, 0, p->node);
    }
    sb_command *c = sb_emit(f->layout, SB_TEXT);
    if (!c) return -1;
    c->x = x; c->y = top; c->w = p->metrics.width; c->h = height;
    c->color = n->style.color; c->font_size = sb_scaled(f->layout, n->style.font_size);
    c->text = p->text; c->node = p->node;
    return 0;
}
static float_edge *active_edge(float_edge *edge, int y) {
    while (edge && edge->top > y) edge = edge->previous;
    while (edge && edge->bottom <= y) edge = edge->below;
    return edge;
}

static int clear_y(const float_context *floats, sb_float side, int y) {
    if ((side & SB_FLOAT_LEFT) && floats->left_bottom > y) y = floats->left_bottom;
    if ((side & SB_FLOAT_RIGHT) && floats->right_bottom > y) y = floats->right_bottom;
    return y;
}

/* Return offsets from the containing content edge, and the next height at
 * which either exclusion can end. Zero means no obstruction on this line. */
static float_space available_space(const flow *f, int y) {
    float_space space = {0, f->width, 0};
    float_edge *left = active_edge(f->floats->left, y);
    float_edge *right = active_edge(f->floats->right, y);
    if (left && left->edge > f->x) {
        space.left = left->edge - f->x;
        if (space.left > f->width) space.left = f->width;
        space.next = left->bottom;
    }
    if (right && right->edge < (int64_t)f->x + f->width) {
        space.right = right->edge > f->x ? right->edge - f->x : 0;
        if (!space.next || right->bottom < space.next) space.next = right->bottom;
    }
    if (space.right < space.left) space.right = space.left;
    return space;
}

static int line_limit(const flow *f) {
    int width = f->first_line ? f->first_width : f->width;
    if (!f->floats->count) return width;
    float_space space = available_space(f, f->y);
    int excluded = f->width - (space.right - space.left);
    return width > excluded ? width - excluded : 0;
}

/* CSS 2.2 §10.8. Baseline participants establish the initial line.
 * Edge-aligned boxes grow it only when their margin box does not fit.
 * Keep the strut fixed for top alignment, then grow above for bottom. */
static int line_geometry(flow *f, int *ascent, int *height) {
    if (add(f->layout, f->ascent, f->descent, height)) return -1;
    *ascent = f->ascent;
    if (f->top_height > *height) *height = f->top_height;
    if (f->bottom_height > *height) {
        if (signed_coordinate(f->layout, (int64_t)*ascent + f->bottom_height - *height, ascent)) return -1;
        *height = f->bottom_height;
    }
    return 0;
}
static int flush_line(flow *f, bool force, bool last) {
    int height, offset = 0;
    fragment *p;
    if (!f->line && !force) return 0;
    int baseline;
    if (line_geometry(f, &baseline, &height)) return -1;
    int limit = line_limit(f);
    if (f->line_width < limit) {
        int spare = limit - f->line_width;
        const sb_style *style = &f->doc->nodes[f->block].style;
        int align = last && style->text_align_last != SB_ALIGN_AUTO
                        ? style->text_align_last : style->text_align;
        if (align == SB_ALIGN_CENTER) offset = spare / 2;
        else if (align == SB_ALIGN_RIGHT) offset = spare;
    }
    if (f->floats->count && add(f->layout, offset, available_space(f, f->y).left, &offset))
        return -1;
    for (p = f->line; p; p = p->next) {
        int anchor = baseline;
        if (p->image) {
            sb_vertical_align align = f->doc->nodes[p->node].style.vertical_align;
            if (align == SB_VALIGN_TOP) anchor = 0;
            else if (align == SB_VALIGN_BOTTOM) anchor = height;
        }
        if (paint_fragment(f, p, f->y, anchor, offset)) return -1;
    }
    if (f->doc->nodes[f->block].style.display == SB_INLINE_BLOCK || f->last_item_baseline ||
        (f->first_item_baseline && !f->has_baseline)) {
        if (signed_coordinate(f->layout, (int64_t)f->y + baseline, &f->last_baseline)) return -1;
        f->has_baseline = true;
    }
    if (signed_coordinate(f->layout, (int64_t)f->y + height, &f->y)) return -1;
    f->line = f->line_last = NULL;
    f->line_width = f->top_height = f->bottom_height = 0;
    f->first_line = false;
    f->ascent = f->strut_ascent; f->descent = f->strut_descent;
    return 0;
}
static int new_fragment(flow *f, size_t node, const char *text, size_t len,
                        bool snapshot, fragment **out) {
    fragment *p = sb_alloc(&f->layout->arena, sizeof *p);
    if (!p) return -1;
    p->text = sb_copy(&f->layout->arena, text, len);
    if (!p->text) return -1;
    p->node = node;
    if (measure(f->layout, f->doc->nodes[node].style.font_size, p->text, &p->metrics)) return -1;
    if (snapshot && snapshot_inline(f, f->doc->nodes[node].style.line_kind != SB_LINE_NORMAL,
                                    &p->inline_above, &p->inline_below)) return -1;
    *out = p;
    return 0;
}
/* Inherited offsets use the declaring element's computed length, including
 * its own line height for percentages. Font measurements are already zoomed. */
static int vertical_offset(flow *f, const sb_node *n, int *shift) {
    while (n->style.vertical_align == SB_VALIGN_INHERIT && n != f->doc->nodes)
        n = &f->doc->nodes[n->parent];
    const sb_style *s = &n->style;
    int64_t basis, divisor;
    if (s->vertical_align == SB_VALIGN_PERCENT) {
        sb_metrics font;
        int above, below;
        if (measure(f->layout, s->font_size, "", &font) ||
            line_extents(f->layout, s, &font, &above, &below)) return -1;
        basis = (int64_t)above + below;
        divisor = 10000;
    } else if (s->vertical_align == SB_VALIGN_EM || s->vertical_align == SB_VALIGN_REM) {
        int font = s->vertical_align == SB_VALIGN_EM ? s->font_size : f->doc->nodes[0].style.font_size;
        basis = sb_scaled(f->layout, font);
        divisor = 100;
    } else {
        basis = f->layout->zoom ? f->layout->zoom : 100;
        divisor = 10000;
    }
    int64_t scaled = basis * s->vertical_shift;
    return signed_coordinate(f->layout, (scaled + (scaled < 0 ? -divisor/2 : divisor/2)) / divisor, shift);
}
static int append_line(flow *f, fragment *p) {
    p->x = f->line_width;
    if (add(f->layout, f->line_width, p->metrics.width, &f->line_width)) return -1;
    int above = p->metrics.ascent, below = p->metrics.descent;
    const sb_node *n = &f->doc->nodes[p->node];
    if (!p->image && line_extents(f->layout, &n->style, &p->metrics, &above, &below)) return -1;
    if (p->image && n->style.vertical_align != SB_VALIGN_BASELINE) {
        sb_vertical_align align = n->style.vertical_align;
        int height;
        if (add(f->layout, above, below, &height)) return -1;
        if (align == SB_VALIGN_TOP || align == SB_VALIGN_BOTTOM) {
            int *limit = align == SB_VALIGN_TOP ? &f->top_height : &f->bottom_height;
            if (height > *limit) *limit = height;
            p->metrics.ascent = align == SB_VALIGN_TOP ? 0 : height;
            p->metrics.descent = height - p->metrics.ascent;
            above = below = 0;
        } else if (align >= SB_VALIGN_PX) {
            int shift;
            if (vertical_offset(f, n, &shift) ||
                signed_coordinate(f->layout, (int64_t)above + shift, &above) ||
                signed_coordinate(f->layout, (int64_t)below - shift, &below)) return -1;
            p->metrics.ascent = above;
            p->metrics.descent = below;
        } else {
            int size = f->doc->nodes[n->parent].style.font_size;
            if (align == SB_VALIGN_MIDDLE) {
                /* Align the midpoint to half the parent's x-height above
                 * its baseline. Custom metrics without x-height use 0.5em. */
                const sb_view *view = f->layout->arena.view;
                int font = sb_scaled(f->layout, size);
                int ex = view->x_height ? view->x_height(font) : (font + 1) / 2;
                above = (int)(((int64_t)height + ex) / 2);
            } else {
                sb_metrics parent;
                if (measure(f->layout, size, "", &parent)) return -1;
                above = align == SB_VALIGN_TEXT_TOP ? parent.ascent : height - parent.descent;
            }
            below = height - above;
            p->metrics.ascent = above;
            p->metrics.descent = below;
        }
    }
    merge_inline(f, above, below);
    merge_inline(f, p->inline_above, p->inline_below);
    p->next = NULL;
    if (f->line_last) f->line_last->next = p; else f->line = p;
    f->line_last = p;
    return 0;
}
/* All styled pieces of a word must opt in; ASCII uses the fast path. */
static bool emergency_word(const flow *f, bool *ascii) {
    *ascii = true;
    for (const fragment *p = f->word; p; p = p->next) {
        if (p->image || !p->text || f->doc->nodes[p->node].style.nowrap ||
            !f->doc->nodes[p->node].style.overflow_wrap ||
            f->doc->nodes[p->node].style.pre) return false;
        for (const unsigned char *c = (const unsigned char *)p->text; *c; ++c) {
            if (*c < 0x21 || *c == 0x7f) return false;
            if (*c >= 0x80) *ascii = false;
        }
    }
    return *ascii || f->layout->arena.view->boundaries != NULL;
}
static int prefix_metrics(flow *f, fragment *p, char *text, size_t length, sb_metrics *m) {
    char saved = text[length];
    text[length] = '\0';
    int result = measure(f->layout, f->doc->nodes[p->node].style.font_size, text, m);
    text[length] = saved;
    return result;
}
/* Exponential search bounds work by the emitted prefix. An optional index
 * maps probes to grapheme boundaries; ASCII probes directly in bytes. */
static int fitting_prefix(flow *f, fragment *p, char *text, const uint32_t *offsets,
                          size_t first, size_t last, size_t base, int available,
                          size_t *chosen, sb_metrics *metrics) {
    size_t good = first, probe = first + 1, bad = 0;
    sb_metrics m;
    while (probe <= last) {
        size_t bytes = offsets ? (size_t)offsets[probe] - base : probe;
        if (prefix_metrics(f, p, text, bytes, &m)) return -1;
        if (m.width > available) { bad = probe; break; }
        good = probe; *metrics = m;
        if (probe == last) break;
        size_t step = probe - first;
        probe = step > (last - first) / 2 ? last : first + step * 2;
    }
    if (bad) {
        size_t lo = good + 1, hi = bad - 1;
        while (lo <= hi) {
            size_t mid = lo + (hi - lo) / 2;
            size_t bytes = offsets ? (size_t)offsets[mid] - base : mid;
            if (prefix_metrics(f, p, text, bytes, &m)) return -1;
            if (m.width <= available) { good = mid; *metrics = m; lo = mid + 1; }
            else hi = mid - 1;
        }
    }
    *chosen = good;
    return 0;
}
static int emergency_flush(flow *f) {
    fragment *p = f->word;
    while (p) {
        fragment *next = p->next;
        char *text = p->text;
        size_t remaining = strlen(text);
        bool whole = true;
        while (remaining) {
            int limit = line_limit(f);
            int available = f->line_width < limit ? limit - f->line_width : 0;
            size_t count = 0;
            sb_metrics m;
            if (whole && p->metrics.width <= available) {
                count = remaining; m = p->metrics;
            } else if (fitting_prefix(f, p, text, NULL, 0, remaining, 0, available, &count, &m)) return -1;
            if (!count && f->line) {
                if (flush_line(f, false, false)) return -1;
                continue;
            }
            if (!count) {
                count = 1;
                if (prefix_metrics(f, p, text, count, &m)) return -1;
            }
            fragment *piece;
            if (count == remaining) {
                piece = p;
                piece->text = text;
            } else {
                piece = sb_alloc(&f->layout->arena, sizeof *piece);
                if (!piece) return -1;
                *piece = *p;
                piece->text = sb_copy(&f->layout->arena, text, count);
                if (!piece->text) return -1;
            }
            piece->metrics = m;
            if (append_line(f, piece)) return -1;
            text += count; remaining -= count; whole = false;
            if (remaining && flush_line(f, false, false)) return -1;
        }
        p = next;
    }
    return 0;
}
typedef struct {
    fragment *part;
    size_t offset, length, position;
} word_cursor;

static void cursor_advance(word_cursor *c, size_t amount) {
    c->offset += amount; c->position += amount;
    if (c->offset == c->length) {
        c->part = c->part->next;
        c->offset = 0;
        c->length = c->part ? strlen(c->part->text) : 0;
    }
}
static int unicode_piece(flow *f, word_cursor *c, size_t length, const sb_metrics *m) {
    fragment *piece = sb_alloc(&f->layout->arena, sizeof *piece);
    if (!piece) return -1;
    *piece = *c->part;
    piece->text = sb_copy(&f->layout->arena, c->part->text + c->offset, length);
    if (!piece->text) return -1;
    piece->metrics = *m;
    if (append_line(f, piece)) return -1;
    cursor_advance(c, length);
    return 0;
}
/* A grapheme may cross inline nodes. Measure its pieces before placing any,
 * then move the entire cluster to the next line if necessary. */
static int spanning_cluster(flow *f, word_cursor *cursor, size_t end) {
    word_cursor scan = *cursor;
    int64_t width = 0;
    while (scan.position < end) {
        size_t n = scan.length - scan.offset;
        sb_metrics m;
        if (n > end - scan.position) n = end - scan.position;
        if (!n || prefix_metrics(f, scan.part, scan.part->text + scan.offset, n, &m)) return -1;
        width += m.width;
        if (width > INT_MAX) return error(f->layout, "layout coordinate overflow");
        cursor_advance(&scan, n);
    }
    if (f->line && (int64_t)f->line_width + width > line_limit(f) && flush_line(f, false, false)) return -1;
    while (cursor->position < end) {
        size_t n = cursor->length - cursor->offset;
        sb_metrics m;
        if (n > end - cursor->position) n = end - cursor->position;
        if (prefix_metrics(f, cursor->part, cursor->part->text + cursor->offset, n, &m) ||
            unicode_piece(f, cursor, n, &m)) return -1;
    }
    return 0;
}
static int unicode_flush_scratch(flow *f, sb_arena *scratch) {
    size_t length = 0, count = 0, index = 0;
    for (fragment *p = f->word; p; p = p->next) {
        size_t n = strlen(p->text);
        if (n > UINT32_MAX - length) return error(f->layout, "word too large");
        length += n;
    }
    if (length == SIZE_MAX) return error(f->layout, "word too large");
    char *text = f->word->text;
    if (f->word->next) {
        text = sb_alloc(scratch, length + 1);
        if (!text) return -1;
        size_t at = 0;
        for (fragment *p = f->word; p; p = p->next) {
            size_t n = strlen(p->text);
            memcpy(text + at, p->text, n); at += n;
        }
        text[length] = 0;
    }
    unsigned char *map = sb_alloc(scratch, length + 1);
    if (!map) return -1;
    if (f->layout->arena.view->boundaries(text, length, map) || !map[0] || !map[length])
        return error(f->layout, "grapheme boundary calculation failed");
    for (size_t i = 0; i <= length; ++i) {
        if (!map[i]) continue;
        if (i < length && ((unsigned char)text[i] & 0xc0) == 0x80)
            return error(f->layout, "invalid grapheme boundary");
        ++count;
    }
    if (count > SIZE_MAX / sizeof(uint32_t)) return error(f->layout, "word too large");
    uint32_t *offsets = sb_alloc(scratch, count * sizeof *offsets);
    if (!offsets) return -1;
    for (size_t i = 0; i <= length; ++i) if (map[i]) offsets[index++] = (uint32_t)i;
    word_cursor c = {f->word, 0, strlen(f->word->text), 0};
    index = 0;
    while (c.position < length) {
        size_t end = c.position + (c.length - c.offset);
        if (offsets[index + 1] > end) {
            if (spanning_cluster(f, &c, offsets[index + 1])) return -1;
            ++index;
            continue;
        }
        size_t lo = index + 1, hi = count;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2;
            if (offsets[mid] <= end) lo = mid + 1; else hi = mid;
        }
        size_t last = lo - 1, chosen;
        int limit = line_limit(f);
        int available = f->line_width < limit ? limit - f->line_width : 0;
        sb_metrics m;
        if (fitting_prefix(f, c.part, c.part->text + c.offset, offsets, index, last,
                           c.position, available, &chosen, &m)) return -1;
        if (chosen == index && f->line) {
            if (flush_line(f, false, false)) return -1;
            continue;
        }
        if (chosen == index) {
            chosen = index + 1;
            if (prefix_metrics(f, c.part, c.part->text + c.offset,
                               (size_t)offsets[chosen] - c.position, &m)) return -1;
        }
        if (unicode_piece(f, &c, (size_t)offsets[chosen] - c.position, &m)) return -1;
        index = chosen;
        if (index < last && flush_line(f, false, false)) return -1;
    }
    return 0;
}
static int unicode_flush(flow *f) {
    sb_arena scratch = {.view = f->layout->arena.view};
    int result = unicode_flush_scratch(f, &scratch);
    sb_release(&scratch);
    return result;
}
/* Resolve the inherited wrap mode at an atomic-inline boundary only when
 * overflow makes that boundary relevant. Parent chains have bounded depth. */
static int atomic_boundary_wrap(flow *f, size_t left, size_t right, bool *wrap) {
    size_t steps = 0;
    while (left != right) {
        size_t *current = left > right ? &left : &right;
        if (*current >= f->doc->count || ++steps > 256 ||
            f->doc->nodes[*current].parent >= *current)
            return error(f->layout, "invalid inline ancestry");
        *current = f->doc->nodes[*current].parent;
    }
    if (left >= f->doc->count) return error(f->layout, "invalid inline ancestry");
    const sb_style *style = &f->doc->nodes[left].style;
    *wrap = !style->nowrap && !style->pre;
    return 0;
}
static int flush_word(flow *f) {
    fragment *space = NULL, *p, *next;
    int64_t needed;
    bool ascii, trailing = f->pending_space && f->space_after_word;
    if (!f->word) return 0;
    if (trailing) f->pending_space = false;
    if ((f->prefix_space || f->pending_space) && f->line &&
        new_fragment(f, f->prefix_space ? f->prefix_node : f->space_node,
                     " ", 1, false, &space)) return -1;
    if (space) {
        space->inline_above = f->prefix_space ? f->prefix_above : f->space_above;
        space->inline_below = f->prefix_space ? f->prefix_below : f->space_below;
    }
    needed = (int64_t)f->line_width + (space ? space->metrics.width : 0) + f->word_width;
    if (f->line && needed > line_limit(f)) {
        bool space_locked = space && (f->prefix_space ? f->prefix_nowrap : f->space_nowrap);
        bool wrap = !space_locked;
        if ((f->line_last->image || f->word->image) && (!space || space_locked)) {
            size_t left = f->line_last->node, right = f->word->node;
            if (space) {
                size_t space_node = f->prefix_space ? f->prefix_node : f->space_node;
                if (f->line_last->image) right = space_node;
                else left = space_node;
            }
            if (atomic_boundary_wrap(f, left, right, &wrap)) return -1;
        }
        if (wrap) {
            if (flush_line(f, false, false)) return -1;
            space = NULL;
        }
    }
    /* A word that cannot begin in the current gap may fit below a
     * shorter float. Each retry advances past at least one margin edge. */
    while (!f->line && f->floats->count && f->word_width > line_limit(f)) {
        float_space area = available_space(f, f->y);
        if (!area.next || (line_limit(f) && emergency_word(f, &ascii))) break;
        f->y = area.next;
    }
    if (space && append_line(f, space)) return -1;
    if (f->word_width > line_limit(f) && emergency_word(f, &ascii)) {
        if (ascii ? emergency_flush(f) : unicode_flush(f)) return -1;
    } else {
        for (p = f->word; p; p = next) {
            next = p->next;
            if (append_line(f, p)) return -1;
        }
    }
    f->word = f->word_last = NULL; f->word_width = 0;
    f->prefix_space = false;
    f->pending_space = trailing;
    f->space_after_word = false;
    return 0;
}
static bool whitespace(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}
/* A focused UAX #14 subset: LB9/LB8a keep marks and joiners with their
 * bases, and LB13/LB14 protect closing/opening punctuation. The mark ranges
 * use Unicode 16 general categories Mn, Mc and Me, plus emoji modifiers. */
typedef struct { uint32_t first, last; } unicode_range;
static const unicode_range combining_ranges[] = {
#include "combining.inc"
};
static bool combining(uint32_t cp) {
    size_t lo = 0, hi = sizeof combining_ranges / sizeof combining_ranges[0];
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (cp < combining_ranges[mid].first) hi = mid;
        else if (cp > combining_ranges[mid].last) lo = mid + 1;
        else return true;
    }
    return false;
}
/* The parser normalizes malformed UTF-8; tolerate a bad byte in direct callers. */
static uint32_t next_codepoint(const char **text) {
    const unsigned char *s = (const unsigned char *)*text;
    uint32_t cp;
    size_t n, i;
    if (s[0] < 0x80) { ++*text; return s[0]; }
    if (s[0] >= 0xc2 && s[0] <= 0xdf) { cp = s[0] & 0x1f; n = 2; }
    else if (s[0] >= 0xe0 && s[0] <= 0xef) { cp = s[0] & 0x0f; n = 3; }
    else if (s[0] >= 0xf0 && s[0] <= 0xf4) { cp = s[0] & 7; n = 4; }
    else { ++*text; return 0xfffd; }
    for (i = 1; i < n; ++i) {
        if (!s[i] || (s[i] & 0xc0) != 0x80) { ++*text; return 0xfffd; }
        cp = (cp << 6) | (s[i] & 0x3f);
    }
    *text += n;
    return cp;
}
enum { BREAK_OTHER, BREAK_CJK, BREAK_OPEN, BREAK_CLOSE, BREAK_MARK, BREAK_JOIN };
static int line_class(uint32_t cp) {
    if (cp == 0x200d) return BREAK_JOIN;
    if (combining(cp)) return BREAK_MARK;
    switch (cp) {
    case '(': case '[': case '{': case 0x2018: case 0x201c:
    case 0x3008: case 0x300a: case 0x300c: case 0x300e: case 0x3010:
    case 0x3014: case 0x3016: case 0x3018: case 0x301a: case 0xff08:
    case 0xff3b: case 0xff5b: case 0xff5f: case 0xff62: return BREAK_OPEN;
    case ')': case ']': case '}': case ',': case '.': case '!': case '?':
    case 0x2019: case 0x201d: case 0x3001: case 0x3002: case 0x3009:
    case 0x300b: case 0x300d: case 0x300f: case 0x3011: case 0x3015:
    case 0x3017: case 0x3019: case 0x301b: case 0xff01: case 0xff09:
    case 0xff0c: case 0xff0e: case 0xff1a: case 0xff1b: case 0xff1f:
    case 0xff3d: case 0xff5d: case 0xff60: case 0xff63: case 0xff64:
        return BREAK_CLOSE;
    /* Small kana and the prolonged sound mark are nonstarters. */
    case 0x3041: case 0x3043: case 0x3045: case 0x3047: case 0x3049:
    case 0x3063: case 0x3083: case 0x3085: case 0x3087: case 0x308e:
    case 0x3095: case 0x3096: case 0x30a1: case 0x30a3: case 0x30a5:
    case 0x30a7: case 0x30a9: case 0x30c3: case 0x30e3: case 0x30e5:
    case 0x30e7: case 0x30ee: case 0x30f5: case 0x30f6: case 0x30fc:
        return BREAK_CLOSE;
    default: break;
    }
    if ((cp >= 0x3400 && cp <= 0x9fff) || (cp >= 0xf900 && cp <= 0xfaff) ||
        (cp >= 0x3040 && cp <= 0x30ff) || (cp >= 0x31f0 && cp <= 0x31ff) ||
        (cp >= 0xff66 && cp <= 0xff9f) || (cp >= 0x1b000 && cp <= 0x1b16f) ||
        (cp >= 0x20000 && cp <= 0x323af)) return BREAK_CJK;
    return BREAK_OTHER;
}
static void reset_break_state(flow *f) {
    f->previous_class = BREAK_OTHER;
    f->join_pending = f->word_has_cjk = false;
}
static int append_word_piece(flow *f, size_t node, const char *start, size_t length) {
    fragment *p;
    if (!length) return 0;
    if (new_fragment(f, node, start, length, true, &p) ||
        add(f->layout, f->word_width, p->metrics.width, &f->word_width)) return -1;
    if (f->word_last) f->word_last->next = p; else f->word = p;
    f->word_last = p;
    return 0;
}
/* A nowrap run can start after a breakable space and then cross inline
 * boundaries. Keep that leading space while collecting interior spaces. */
static void hold_prefix_space(flow *f) {
    f->prefix_space = true;
    f->prefix_nowrap = f->space_nowrap;
    f->prefix_node = f->space_node;
    f->prefix_above = f->space_above;
    f->prefix_below = f->space_below;
    f->pending_space = false;
}
static int pre_first_line_width(flow *f, size_t node, const char *s, int *width) {
    int total = 0;
    while (*s && *s != '\n') {
        const char *start = s, *text;
        sb_metrics m;
        if (*s == '\t') { text = "        "; ++s; }
        else {
            while (*s && *s != '\n' && *s != '\t') ++s;
            text = sb_copy(&f->layout->arena, start, (size_t)(s - start));
            if (!text) return -1;
        }
        if (measure(f->layout, f->doc->nodes[node].style.font_size, text, &m) ||
            add(f->layout, total, m.width, &total)) return -1;
    }
    *width = total;
    return 0;
}
static int pre_content(flow *f, size_t node, const char *s) {
    int break_above = 0, break_below = 0;
    bool break_cached = false;
    if (!*s) return 0;
    if (flush_word(f)) return -1;
    if (f->pending_space && f->line) {
        fragment *space;
        int next_width;
        if (new_fragment(f, f->space_node, " ", 1, false, &space) ||
            pre_first_line_width(f, node, s, &next_width)) return -1;
        space->inline_above = f->space_above; space->inline_below = f->space_below;
        if ((int64_t)f->line_width + space->metrics.width + next_width > line_limit(f)) {
            if (flush_line(f, false, false)) return -1;
        } else if (append_line(f, space)) return -1;
    }
    f->pending_space = false;
    while (*s) {
        fragment *p;
        if (*s == '\n') {
            if (!break_cached) {
                if (break_extents(f, node, &break_above, &break_below)) return -1;
                break_cached = true;
            }
            merge_inline(f, break_above, break_below);
            if (flush_line(f, true, true)) return -1;
            ++s;
        } else if (*s == '\t') {
            if (new_fragment(f, node, "        ", 8, true, &p) || append_line(f, p)) return -1;
            ++s;
        } else {
            const char *start = s;
            while (*s && *s != '\n' && *s != '\t') ++s;
            if (new_fragment(f, node, start, (size_t)(s - start), true, &p) || append_line(f, p)) return -1;
        }
    }
    return 0;
}
static int text_content(flow *f, size_t node, const char *s) {
    const sb_style *style = &f->doc->nodes[node].style;
    if (style->pre) {
        reset_break_state(f);
        return pre_content(f, node, s);
    }
    while (*s) {
        if (style->pre_line && *s == '\n') {
            int above, below;
            if (flush_word(f) || break_extents(f, node, &above, &below)) return -1;
            merge_inline(f, above, below);
            if (flush_line(f, true, true)) return -1;
            f->pending_space = false;
            reset_break_state(f);
            ++s;
        } else if (whitespace((unsigned char)*s)) {
            if (style->nowrap && f->word && f->pending_space && !f->space_after_word)
                hold_prefix_space(f);
            if (f->word && ((!style->nowrap && !f->space_after_word) ||
                            (f->pending_space && !f->space_after_word)))
                if (flush_word(f)) return -1;
            reset_break_state(f);
            if (!f->pending_space) {
                f->space_node = node;
                f->space_nowrap = style->nowrap;
                f->space_after_word = f->word != NULL;
                if (snapshot_inline(f, f->doc->nodes[node].style.line_kind != SB_LINE_NORMAL,
                                    &f->space_above, &f->space_below)) return -1;
            } else if (!style->nowrap) f->space_nowrap = false;
            f->pending_space = true;
            if (f->space_after_word && !f->space_nowrap && flush_word(f)) return -1;
            do { ++s; } while (whitespace((unsigned char)*s) && !(style->pre_line && *s == '\n'));
        } else {
            const char *start = s;
            if (style->nowrap && !f->word && f->pending_space) hold_prefix_space(f);
            if (f->word && f->pending_space && f->space_after_word) {
                if (f->space_nowrap) {
                    if (append_word_piece(f, f->space_node, " ", 1)) return -1;
                    f->pending_space = f->space_after_word = false;
                } else if (flush_word(f)) return -1;
            }
            while (*s && !whitespace((unsigned char)*s)) {
                const char *here = s;
                int kind = line_class(next_codepoint(&s));
                bool opportunity = !style->nowrap && kind != BREAK_MARK && kind != BREAK_JOIN &&
                    !f->join_pending && f->previous_class != BREAK_OPEN &&
                    kind != BREAK_CLOSE &&
                    (f->previous_class == BREAK_CJK || kind == BREAK_CJK ||
                     (f->previous_class == BREAK_CLOSE && f->word_has_cjk));
                if (opportunity && (f->word || here > start)) {
                    if (append_word_piece(f, node, start, (size_t)(here - start)) || flush_word(f)) return -1;
                    start = here;
                    f->word_has_cjk = false;
                }
                if (kind == BREAK_JOIN) f->join_pending = true;
                else if (kind != BREAK_MARK) {
                    f->previous_class = kind;
                    f->join_pending = false;
                    if (kind == BREAK_CJK) f->word_has_cjk = true;
                }
            }
            if (append_word_piece(f, node, start, (size_t)(s - start))) return -1;
        }
    }
    return 0;
}
/* Empty inline targets still need a document position without affecting flow. */
static bool empty_inline(const sb_document *doc, size_t node) {
    size_t i;
    for (i = doc->nodes[node].first; i; i = doc->nodes[i].next) {
        const sb_node *n = &doc->nodes[i];
        const char *s;
        if (n->style.display == SB_NONE) continue;
        if (!n->tag) {
            for (s = n->text; *s; ++s) if (!whitespace((unsigned char)*s)) return false;
        } else if (sb_control_node(n) || !strcmp(n->tag, "br") || !strcmp(n->tag, "img") ||
                   n->style.display == SB_BLOCK || n->style.display == SB_INLINE_BLOCK ||
                   !empty_inline(doc, i)) return false;
    }
    return true;
}
static int marker(flow *f, size_t node) {
    int x;
    sb_command *c;
    if (signed_coordinate(f->layout, (int64_t)f->x + (f->first_line ? f->indent : 0) +
                          f->line_width + f->word_width + available_space(f, f->y).left, &x)) return -1;
    c = sb_emit(f->layout, SB_MARKER);
    if (!c) return -1;
    c->x = x; c->y = f->y; c->node = node;
    return 0;
}
static int ratio_size(sb_layout *l, int value, int numerator, int denominator, int *out) {
    int64_t result = ((int64_t)value * numerator + denominator / 2) / denominator;
    if (result > INT_MAX) return error(l, "ratio dimensions overflow");
    *out = (int)result;
    return 0;
}
/* CSS Sizing 4 §4.1. Transfer the specified box, returning a content
 * size. The combined auto-and-ratio form always uses the content box. */
static int aspect_transfer(sb_layout *l, const sb_style *s, bool to_height,
                           int source, int source_edges, int dest_edges, int *out) {
    bool border = s->border_box && !s->ratio_auto;
    int width = s->ratio_width, height = s->ratio_height;
    if (border && add(l, source, source_edges, &source)) return -1;
    if (ratio_size(l, source, to_height ? height : width, to_height ? width : height, out)) return -1;
    if (border) *out = content_limit(*out, dest_edges);
    return 0;
}
/* Resolve an automatic width before rounding a percentage height. Rounding
 * the source first turns 50% of 25px at a 2:1 ratio into 26px instead of
 * 25px. Forced sizes and offset-dependent spans use their actual geometry. */
static int aspect_width(sb_layout *l, const sb_style *s, int source, int basis,
                        int vertical, int horizontal, int *out) {
    if (!percent_height(s->height) || basis < 0 || s->position == SB_ABSOLUTE)
        return aspect_transfer(l, s, false, source, vertical, horizontal, out);
    bounds limits;
    if (height_bounds(l, s, basis, vertical, &limits)) return -1;
    int64_t exact = size_exact(l, s->height, basis, true);
    if (s->border_box) exact -= (int64_t)vertical * 10000;
    if (exact > (int64_t)limits.max * 10000) exact = (int64_t)limits.max * 10000;
    if (exact < (int64_t)limits.min * 10000) exact = (int64_t)limits.min * 10000;
    bool border = s->border_box && !s->ratio_auto;
    if (border) exact += (int64_t)vertical * 10000;
    /* At most twice INT_MAX times 10,000 and a 16-bit numerator. */
    int64_t divisor = (int64_t)s->ratio_height * 10000;
    int64_t width = (exact * s->ratio_width + divisor / 2) / divisor;
    if (width > INT_MAX) return error(l, "ratio dimensions overflow");
    *out = border ? content_limit((int)width, horizontal) : (int)width;
    return 0;
}

/* An explicit ratio overrides the decoded ratio. With the auto keyword
 * a loaded image retains its natural content-box ratio. */
static int image_transfer(sb_layout *l, const sb_node *n, bool to_height, int source,
                          int horizontal, int vertical, int *out) {
    const sb_style *s = &n->style;
    if (s->ratio_width && !s->ratio_auto)
        return aspect_transfer(l, s, to_height, source, to_height ? horizontal : vertical,
                               to_height ? vertical : horizontal, out);
    return ratio_size(l, source, to_height ? n->image_height : n->image_width,
                      to_height ? n->image_width : n->image_height, out);
}
static int atomic_dimensions(sb_layout *l, const sb_node *n, int available, int height_basis,
                            int *w, int *h) {
    const sb_style *s = &n->style;
    int padding[4], horizontal, vertical, width = s->width, height = s->height;
    bool auto_w = width == 0, auto_h = !has_height(height, height_basis);
    bool ratio = s->display != SB_INLINE_BLOCK;
    if (box_edges(l, s, available, padding, &horizontal, &vertical)) return -1;
    if (auto_w) *w = sb_scaled(l, n->image_width);
    else {
        if (resolved_width(l, s, width, available, horizontal, w)) return -1;
        if (s->border_box) *w = *w > horizontal ? *w - horizontal : 0;
    }
    if (auto_h) *h = sb_scaled(l, n->image_height);
    else {
        if (resolved_height(l, s, height, height_basis, vertical, h)) return -1;
        if (s->border_box) *h = *h > vertical ? *h - vertical : 0;
    }
    if (ratio && auto_h && (!auto_w || (s->ratio_width && !s->ratio_auto)) &&
        image_transfer(l, n, true, *w, horizontal, vertical, h)) return -1;
    if (ratio && auto_w && !auto_h && image_transfer(l, n, false, *h, horizontal, vertical, w)) return -1;
    bounds horizontal_limits, vertical_limits;
    if (width_bounds(l, s, available, horizontal, &horizontal_limits) ||
        height_bounds(l, s, height_basis, vertical, &vertical_limits)) return -1;
    int used = constrained(*w, horizontal_limits);
    if (ratio && used != *w && auto_h && image_transfer(l, n, true, used, horizontal, vertical, h)) return -1;
    *w = used;
    used = constrained(*h, vertical_limits);
    if (ratio && used != *h && auto_w) {
        if (image_transfer(l, n, false, used, horizontal, vertical, w)) return -1;
        *w = constrained(*w, horizontal_limits);
    }
    *h = used;
    return 0;
}
/* Grid may have already applied the item's min/max against fractional
 * grid lines. Do not clamp those axes again against rounded dimensions. */
typedef struct {
    int width, height;
    bool constrained_x, constrained_y;
    sb_paint_edges edges;
} block_size;
static block_size block_dimensions(int width, int height) {
    return (block_size){.width = width, .height = height};
}
static int block(sb_layout *, const sb_document *, size_t, int, int, int, int *, const char *, int, int, int, block_size, block_geometry *, float_context *, flow *);
static int translate_commands(sb_layout *l, size_t first, size_t after, int64_t dx, int64_t dy) {
    size_t i;
    for (i = first; i < after; ++i) {
        const sb_command *c = &l->commands[i];
        int64_t x, y;
        if (c->op == SB_POP_CLIP) continue;
        x = (int64_t)c->x + dx; y = (int64_t)c->y + dy;
        if (x < INT_MIN || x > INT_MAX || y < INT_MIN || y > INT_MAX ||
            x + c->w > INT_MAX || y + c->h > INT_MAX)
            return error(l, "position coordinate overflow");
    }
    for (i = first; i < after; ++i) {
        sb_command *c = &l->commands[i];
        if (c->op == SB_POP_CLIP) continue;
        c->x = (int)((int64_t)c->x + dx); c->y = (int)((int64_t)c->y + dy);
    }
    return 0;
}
static int record_layer(flow *f, const sb_style *style, size_t first) {
    sb_layer *layer = sb_alloc(&f->layout->arena, sizeof *layer);
    if (!layer) return -1;
    layer->first = first; layer->after = f->layout->count; layer->parent_clip = f->clip;
    layer->sequence = ++f->layer_sequence;
    layer->anchor = first; /* Preserved when a deferred subtree moves. */
    layer->auto_z = !style->z_index_set && !style->z_index;
    layer->z = style->z_index; layer->next = f->layout->layers; f->layout->layers = layer;
    return 0;
}
/* An indefinite containing height makes a relative percentage on that
 * axis behave as auto. A length on the opposite side can then apply. */
static int relative_offsets(sb_layout *l, const sb_style *s, size_t first, size_t after,
                            int width, int height) {
    unsigned mask = s->inset_mask;
    if (height < 0) mask &= ~(s->inset_percent & 5u);
    int64_t dx = 0, dy = 0;
    int value;
    if (mask & 10u) {
        unsigned side = mask & 8u ? 3 : 1;
        if (scaled_inset(l, s, side, width, &value)) return -1;
        dx = side == 3 ? value : -(int64_t)value;
    }
    if (mask & 5u) {
        unsigned side = mask & 1u ? 0 : 2;
        if (scaled_inset(l, s, side, height, &value)) return -1;
        dy = side == 0 ? value : -(int64_t)value;
    }
    return translate_commands(l, first, after, dx, dy);
}
static int finish_relative(flow *f, const sb_style *style, size_t first) {
    if (relative_offsets(f->layout, style, first, f->layout->count, f->width, f->child_height)) return -1;
    return record_layer(f, style, first);
}
/* Numeric z-index also creates a layer on static flex and grid items. */
static int finish_item(flow *f, const sb_style *s, size_t first) {
    if (s->position == SB_RELATIVE) return finish_relative(f, s, first);
    return s->z_index_set ? record_layer(f, s, first) : 0;
}

/* Independent formatting contexts must fit beside earlier floats or
 * start lower. Their margins can overlap a float, their border boxes cannot.
 * Percentage widths still refer to the original containing block. */
static int avoid_floats(flow *f, const sb_style *s, int *x, int *width, int *y) {
    int padding[4], edges, vertical, required = 0;
    int margins[4];
    if (box_margins(f->layout, s, *width, margins)) return -1;
    int ml = margins[3], mr = margins[1];
    if (box_edges(f->layout, s, *width, padding, &edges, &vertical)) return -1;
    if (s->width && resolved_width(f->layout, s, s->width, *width, edges, &required)) return -1;
    bounds limits;
    if (width_bounds(f->layout, s, *width, edges, &limits)) return -1;
    if (s->border_box) required = content_limit(required, edges);
    if (add(f->layout, constrained(required, limits), edges, &required)) return -1;
    for (;;) {
        float_space area = available_space(f, *y);
        if (!area.next) return 0;
        int left = area.left > ml ? area.left : ml;
        int64_t edge = (int64_t)*width - mr;
        int right = area.right < edge ? area.right : (int)edge;
        if ((int64_t)right - left >= required && (s->width || right > left)) {
            if (signed_coordinate(f->layout, (int64_t)right - left + ml + mr, width)) return -1;
            return signed_coordinate(f->layout, (int64_t)*x + left - ml, x);
        }
        *y = area.next;
    }
}

static int fit_auto_width(flow *, size_t, int, int, int *);
static bool stretches_between_insets(const sb_node *node) {
    return !node->style.height && (node->style.inset_mask & 5u) == 5u && strcmp(node->tag, "img");
}
static int positioned_block(flow *f, size_t node, int x, int width, const char *marker_label, int gutter) {
    const sb_node *n = &f->doc->nodes[node];
    const sb_style *s = &f->doc->nodes[node].style;
    bool absolute = s->position == SB_ABSOLUTE;
    flow *cb = absolute ? f->containing : f;
    size_t first = f->layout->count;
    block_geometry box;
    int bottom, initial_y = f->y, static_x = x, percentage_basis = width;
    int left = 0, right = 0;
    bool join = !absolute && (!n->tag || strcmp(n->tag, "img")) && !s->clear_side &&
                !f->floats->count && f->sibling_pending &&
                f->sibling_end == f->y;
    if (join && signed_coordinate(f->layout, (int64_t)initial_y - f->sibling_positive -
                                  f->sibling_negative, &initial_y)) return -1;
    if (!absolute && s->clear_side) {
        int margins[4];
        if (box_margins(f->layout, s, percentage_basis, margins)) return -1;
        int mt = margins[0];
        int cleared = clear_y(f->floats, s->clear_side, initial_y);
        if (cleared > initial_y && (int64_t)cleared - mt > initial_y &&
            signed_coordinate(f->layout, (int64_t)cleared - mt, &initial_y)) return -1;
    }
    if (absolute) {
        if ((s->inset_mask & 2u) && scaled_inset(f->layout, s, 1, cb->padding_width, &right)) return -1;
        if ((s->inset_mask & 8u) && scaled_inset(f->layout, s, 3, cb->padding_width, &left)) return -1;
        x = cb->padding_x; width = percentage_basis = cb->padding_width; initial_y = cb->padding_y;
        if (!s->width && (s->inset_mask & 10u) == 10u) {
            int64_t available = (int64_t)width - left - right;
            if (available > INT_MAX) return error(f->layout, "position width overflow");
            width = available > 0 ? (int)available : 0;
        }
    }
    bool isolate = absolute || s->clip_overflow || s->flow_root || s->flex_row || s->grid;
    if (isolate && !absolute && f->floats->count && x == f->x &&
        avoid_floats(f, s, &x, &width, &initial_y)) return -1;
    int forced = -1;
    if ((s->fit_content_width || (absolute && !s->width && (s->inset_mask & 10u) != 10u)) &&
        fit_auto_width(f, node, width, percentage_basis, &forced)) return -1;
    bool defer = absolute && (cb != f || percent_height(s->height) || percent_height(s->min_height) ||
        percent_height(s->max_height) || stretches_between_insets(&f->doc->nodes[node]));
    f->joining_sibling = join;
    if (!defer && block(f->layout, f->doc, node, x, width, initial_y, &bottom,
                        marker_label, gutter, percentage_basis, absolute ? cb->child_height : f->child_height,
                        block_dimensions(forced, -1), &box, isolate ? NULL : f->floats, f)) return -1;
    f->joining_sibling = false;
    if (!absolute) {
        /* A negative top margin can paint above an ancestor's content
         * edge. Keep explicit overflow clips, including padding clips. */
        if (box.y < initial_y) {
            for (flow *path = f; path && path->layout == f->layout; path = path->parent) {
                if (path->doc->nodes[path->block].style.clip_overflow) break;
                sb_command *clip = &path->layout->commands[path->clip];
                if (box.y < clip->y) clip->overflow_visible = true;
            }
        }
        int previous_ink = f->sibling_ink_bottom;
        f->y = bottom;
        f->sibling_pending = false;
        if (!s->clear_side && !f->floats->count) {
            int margins[4], padding[4], horizontal, vertical;
            if (box_margins(f->layout, s, percentage_basis, margins) ||
                box_edges(f->layout, s, percentage_basis, padding, &horizontal, &vertical)) return -1;
            int positive = margins[2] > 0 ? margins[2] : 0;
            int negative = margins[2] < 0 ? margins[2] : 0;
            bool empty = !n->first && box.height == 0 && !vertical && !s->min_height &&
                         !s->grid && !s->flex_row && !s->flow_root &&
                         (!s->clip_overflow || s->overflow_clip_only);
            if (empty) {
                if (box.top_positive > positive) positive = box.top_positive;
                if (box.top_negative < negative) negative = box.top_negative;
                if (signed_coordinate(f->layout, (int64_t)initial_y + positive + negative, &f->y)) return -1;
            }
            f->sibling_positive = positive;
            f->sibling_negative = negative;
            f->sibling_end = f->y;
            f->sibling_pending = true;
            if (signed_coordinate(f->layout, (int64_t)box.y + box.height, &f->sibling_ink_bottom)) return -1;
            /* A later negative margin can leave an earlier sibling below
             * the flow end; retain its hit-test extent without changing
             * the containing block's used height. */
            if (join && previous_ink > f->y && previous_ink > f->collapse_overflow)
                f->collapse_overflow = previous_ink;
        }
        if (box.collapse_overflow > f->collapse_overflow) f->collapse_overflow = box.collapse_overflow;
        return s->position == SB_RELATIVE ? finish_relative(f, s, first) : 0;
    }

    if (record_layer(f, s, first)) return -1;
    positioned *p = sb_alloc(&f->layout->arena, sizeof *p);
    if (!p) return -1;
    p->layer = f->layout->layers;
    p->style = s; p->static_x = static_x; p->static_y = f->y;
    p->next = cb->absolute; cb->absolute = p;
    if (!defer) p->box = box;
    else {
        /* Reserve paint order now. Layout the subtree just once, after
         * later in-flow siblings have contributed to the parent's height. */
        pending_height *h = sb_alloc(&f->layout->arena, sizeof *h);
        if (!h) return -1;
        *h = (pending_height){.node = node, .width = width, .forced_width = forced, .gutter = gutter};
        /* Deferred layout occurs after intervening block clips have closed.
         * Recreate that clip path when the subtree is emitted. */
        for (flow *path = f; path != cb; path = path->parent) {
            pending_clip *clip = sb_alloc(&f->layout->arena, sizeof *clip);
            if (!clip) return -1;
            *clip = (pending_clip){path->clip, h->clips};
            h->clips = clip;
        }
        if (marker_label && !(h->marker = sb_copy(&f->layout->arena, marker_label,
                                                 strlen(marker_label)))) return -1;
        p->pending = h;
        f->layout->reordered = true;
    }
    return 0;
}

static int layout_positioned(flow *f, positioned *p, int containing_height, int64_t available) {
    const pending_height *h = p->pending;
    int height = -1, bottom;
    if (stretches_between_insets(&f->doc->nodes[h->node])) {
        int padding[4], horizontal, vertical;
        if (box_edges(f->layout, p->style, f->padding_width, padding, &horizontal, &vertical) ||
            nonnegative_size(f->layout, available - vertical, &height)) return -1;
    }
    size_t parent_clip = f->clip, clips = 0;
    for (pending_clip *c = h->clips; c; c = c->next) {
        sb_command copy = f->layout->commands[c->index];
        sb_command *push = sb_emit(f->layout, SB_PUSH_CLIP);
        if (!push) return -1;
        *push = copy;
        /* A static ancestor between an absolute box and its containing
         * block does not clip the positioned box (CSS overflow exception). */
        push->overflow_visible = true;
        parent_clip = f->layout->count - 1;
        ++clips;
    }
    p->layer->parent_clip = parent_clip;
    p->layer->first = f->layout->count;
    if (block(f->layout, f->doc, h->node, f->padding_x, h->width, f->padding_y,
              &bottom, h->marker, h->gutter, f->padding_width, containing_height,
              block_dimensions(h->forced_width, height), &p->box, NULL, f)) return -1;
    p->layer->after = f->layout->count;
    while (clips--) if (!sb_emit(f->layout, SB_POP_CLIP)) return -1;
    return 0;
}

/* Lay out the float as its own formatting context. Its outer margin box
 * determines exclusions. Relative displacement only moves painted content. */
static int place_float(flow *f, size_t node) {
    const sb_node *n = &f->doc->nodes[node];
    const sb_style *s = &n->style;
    bool left = s->float_side == SB_FLOAT_LEFT;
    float_context *floats = f->floats;
    block_geometry box;
    int bottom, forced = -1;
    if (flush_word(f)) return -1;
    if (!s->width && strcmp(n->tag, "img") && fit_auto_width(f, node, f->width, f->width, &forced)) return -1;
    size_t first = f->layout->count;
    if (block(f->layout, f->doc, node, f->x, f->width, f->y, &bottom, NULL, 0,
              f->width, f->child_height, block_dimensions(forced, -1), &box, NULL, f)) return -1;
    int margins[4];
    if (box_margins(f->layout, s, f->width, margins)) return -1;
    int ml = margins[3], mr = margins[1];
    int width, height, origin = f->y;
    if (nonnegative_size(f->layout, (int64_t)bottom - origin, &height) ||
        nonnegative_size(f->layout, (int64_t)box.width + ml + mr, &width)) return -1;
    int y = clear_y(floats, s->clear_side, f->y);
    if (y < floats->last_top) y = floats->last_top;
    float_space space;
    bool finish_line = false;
    for (;;) {
        space = available_space(f, y);
        int room = space.right - space.left;
        if (!finish_line && f->line && y == f->y && (int64_t)width + f->line_width > room) {
            /* Keep pending text outside the float's translated command range. */
            int ascent, line_height;
            if (line_geometry(f, &ascent, &line_height) || add(f->layout, y, line_height, &y)) return -1;
            finish_line = true;
            continue;
        }
        if (width <= room || !space.next) break;
        y = space.next;
    }
    int64_t x = (int64_t)f->x + (left ? space.left : space.right - width);
    if (translate_commands(f->layout, first, f->layout->count, x + ml - box.x, (int64_t)y - origin) ||
        (s->position == SB_RELATIVE && finish_relative(f, s, first))) return -1;
    if (finish_line && flush_line(f, false, false)) return -1;
    floats->last_top = y;
    if (!height) return 0;
    float_edge *edge = sb_alloc(&f->layout->arena, sizeof *edge);
    if (!edge) return -1;
    edge->top = y;
    if (add(f->layout, y, height, &edge->bottom) ||
        signed_coordinate(f->layout, left ? x + width : x, &edge->edge)) return -1;
    float_edge **head = left ? &floats->left : &floats->right;
    int *lowest = left ? &floats->left_bottom : &floats->right_bottom;
    edge->previous = *head;
    edge->below = active_edge(*head, edge->bottom);
    *head = edge;
    if (edge->bottom > *lowest) *lowest = edge->bottom;
    ++floats->count;
    return 0;
}

static bool list_item(const sb_node *n) {
    return n->tag && !strcmp(n->tag, "li") && n->style.display == SB_BLOCK;
}
static int ordered_label(sb_layout *layout, const sb_node *item, int64_t *number,
                         int direction, char *label, size_t size) {
    if (item->has_list_number) *number = item->list_number;
    int n = snprintf(label, size, "%" PRId64 ".", *number);
    if (n < 0 || (size_t)n >= size) return error(layout, "list number too large");
    if ((direction > 0 && *number == INT64_MAX) ||
        (direction < 0 && *number == INT64_MIN))
        return error(layout, "list number overflow");
    *number += direction;
    return 0;
}
/* Lay out a text run and its inline descendants in a separate context. Keep the
 * commands with its fragment until wrapping and baseline alignment determine
 * the origin. Style resolution has excluded independent descendant layers. */
static int inline_text_box(flow *f, size_t node) {
    sb_layout *l = f->layout;
    const sb_style *s = &f->doc->nodes[node].style;
    int margin[4], bottom, width = -1;
    block_geometry box;
    if (flush_word(f) || box_margins(l, s, f->width, margin)) return -1;
    if (!s->width && !s->grid && !(s->ratio_width && has_height(s->height, f->child_height)) &&
        fit_auto_width(f, node, f->width, f->width, &width)) return -1;
    size_t first = l->count;
    if (block(l, f->doc, node, 0, f->width, 0, &bottom, NULL, 0, f->width,
              f->child_height, block_dimensions(width, -1), &box, NULL, f)) return -1;
    fragment *p = sb_alloc(&l->arena, sizeof *p);
    inline_image *image = sb_alloc(&l->arena, sizeof *image);
    if (!p || !image) return -1;
    image->left = box.x; image->top = box.y;
    image->box_width = box.width; image->box_height = box.height;
    image->count = l->count - first;
    size_t bytes = image->count * sizeof *image->commands;
    image->commands = sb_alloc(&l->arena, bytes);
    if (!image->commands) return -1;
    memcpy(image->commands, l->commands + first, bytes);
    memset(l->commands + first, 0, bytes);
    l->count = first;
    p->image = image; p->node = node;
    p->metrics.ascent = box.baseline;
    if (snapshot_inline(f, false, &p->inline_above, &p->inline_below) ||
        nonnegative_size(l, (int64_t)box.width + margin[3] + margin[1], &p->metrics.width) ||
        signed_coordinate(l, (int64_t)(bottom > 0 ? bottom : 0) - box.baseline,
                          &p->metrics.descent)) return -1;
    f->word = f->word_last = p; f->word_width = p->metrics.width;
    return flush_word(f);
}
static int children(flow *f, size_t node) {
    size_t i;
    const sb_node *parent = &f->doc->nodes[node];
    const char *parent_tag = parent->tag;
    bool list = parent_tag && (!strcmp(parent_tag, "ul") || !strcmp(parent_tag, "ol"));
    bool ordered = list && !strcmp(parent_tag, "ol");
    int direction = ordered && parent->list_reversed ? -1 : 1;
    int64_t start = 1, ordinal;
    int minimum_gutter = sb_scaled(f->layout, 20);
    int gap = sb_scaled(f->layout, 5);
    int gutter = f->width < minimum_gutter ? f->width : minimum_gutter;
    if (ordered) {
        if (parent->has_list_number) start = parent->list_number;
        else if (parent->list_reversed) {
            start = 0;
            for (i = parent->first; i; i = f->doc->nodes[i].next) {
                if (list_item(&f->doc->nodes[i])) {
                    if (start == INT64_MAX) return error(f->layout, "list too long");
                    ++start;
                }
            }
        }
        ordinal = start;
        for (i = parent->first; i; i = f->doc->nodes[i].next) {
            const sb_node *item = &f->doc->nodes[i];
            if (list_item(item)) {
                char label[32]; sb_metrics m;
                if (ordered_label(f->layout, item, &ordinal, direction, label, sizeof label) ||
                    measure(f->layout, item->style.font_size, label, &m)) return -1;
                if ((int64_t)m.width + gap > gutter) {
                    int64_t needed = (int64_t)m.width + gap;
                    gutter = needed > f->width ? f->width : (int)needed;
                }
            }
        }
    }
    ordinal = start;
    for (i = f->doc->nodes[node].first; i; i = f->doc->nodes[i].next) {
        const sb_node *n = &f->doc->nodes[i];
        if (n->style.display == SB_NONE) continue;
        if (!n->tag) {
            if (text_content(f, i, n->text)) return -1;
        } else if (n->style.float_side && n->style.position != SB_ABSOLUTE &&
                   !sb_control_node(n) && strcmp(n->tag, "br") &&
                   (!f->doc->nodes[f->block].style.flex_row && !f->doc->nodes[f->block].style.grid)) {
            if (place_float(f, i)) return -1;
        } else if (sb_control_node(n)) {
            int width, height;
            fragment *p;
            reset_break_state(f);
            if (n->style.display == SB_BLOCK) {
                if (flush_word(f) || flush_line(f, false, true)) return -1;
                f->pending_space = false;
            } else if (flush_word(f)) return -1;
            if (n->checkbox) width = height = sb_scaled(f->layout, 18);
            else {
                sb_metrics m;
                int padding = sb_scaled(f->layout, 6);
                if (n->style.width) {
                    if (resolved_width(f->layout, &n->style, n->style.width, f->width, 0, &width)) return -1;
                } else if (n->button) {
                    char label[516];
                    int horizontal = sb_scaled(f->layout, 12);
                    int available = (int64_t)horizontal * 2 >= f->width ? 0 : f->width - horizontal * 2;
                    if (sb_ellipsize(n->button, label, sizeof label,
                                     sb_scaled(f->layout, n->style.font_size), available,
                                     f->layout->arena.view->measure, f->layout->arena.view->context,
                                     f->layout->arena.view->boundaries))
                        return error(f->layout, "button caption measurement failed");
                    if (measure(f->layout, n->style.font_size, label, &m)) return -1;
                    if (strcmp(label, n->button)) width = f->width;
                    else if (add(f->layout, m.width, horizontal, &width) ||
                             add(f->layout, width, horizontal, &width)) return -1;
                    if (width > f->width) width = f->width;
                } else {
                    width = sb_scaled(f->layout, 240);
                    if (width > f->width) width = f->width;
                }
                bounds limits;
                if (width_bounds(f->layout, &n->style, f->width, 0, &limits)) return -1;
                width = constrained(width, limits);
                if (measure(f->layout, n->style.font_size, "", &m) ||
                    add(f->layout, m.ascent, m.descent, &height) ||
                    add(f->layout, height, padding, &height) ||
                    add(f->layout, height, padding, &height)) return -1;
            }
            p = sb_alloc(&f->layout->arena, sizeof *p);
            if (!p) return -1;
            p->image = sb_alloc(&f->layout->arena, sizeof *p->image);
            if (!p->image) return -1;
            p->node = i;
            if (snapshot_inline(f, false, &p->inline_above, &p->inline_below)) return -1;
            p->image->checkbox = n->checkbox; p->image->field = n->field != NULL; p->image->choice = n->choice != NULL; p->image->button = n->button != NULL;
            p->image->width = p->image->box_width = width;
            p->image->height = p->image->box_height = height;
            p->metrics = (sb_metrics){width, height, 0};
            f->word = f->word_last = p; f->word_width = width;
            if (flush_word(f)) return -1;
            if (n->style.display == SB_BLOCK) {
                if (flush_line(f, false, true)) return -1;
                f->pending_space = false;
            }
        } else if (n->style.display == SB_INLINE_BLOCK &&
                   (n->first || n->style.flex_row || n->style.grid || n->style.ratio_width)) {
            reset_break_state(f);
            if (inline_text_box(f, i)) return -1;
            reset_break_state(f);
        } else if (n->style.display == SB_INLINE_BLOCK || !strcmp(n->tag, "img")) {
            reset_break_state(f);
            if (n->style.display == SB_BLOCK) {
                if (flush_word(f) || flush_line(f, false, true)) return -1;
                f->pending_space = false;
            }
            if (n->style.display == SB_INLINE_BLOCK ||
                (n->pixels && n->image_width > 0 && n->image_height > 0)) {
                if (n->style.display == SB_BLOCK) {
                    if (positioned_block(f, i, f->x, f->width, NULL, 0)) return -1;
                } else {
                    int iw, ih, padding[4], horizontal, vertical, bw, bh, outer_width, outer_height;
                    int margin[4];
                    fragment *p;
                    if (flush_word(f) || atomic_dimensions(f->layout, n, f->width, f->child_height, &iw, &ih)) return -1;
                    if (box_margins(f->layout, &n->style, f->width, margin)) return -1;
                    if (box_edges(f->layout, &n->style, f->width, padding, &horizontal, &vertical) ||
                        add(f->layout, iw, horizontal, &bw) ||
                        add(f->layout, ih, vertical, &bh) ||
                        nonnegative_size(f->layout, (int64_t)bw + margin[3] + margin[1], &outer_width) ||
                        nonnegative_size(f->layout, (int64_t)bh + margin[0] + margin[2], &outer_height)) return -1;
                    p = sb_alloc(&f->layout->arena, sizeof *p);
                    if (!p) return -1;
                    p->node = i;
                    if (snapshot_inline(f, false, &p->inline_above, &p->inline_below)) return -1;
                    p->image = sb_alloc(&f->layout->arena, sizeof *p->image);
                    if (!p->image) return -1;
                    p->image->width = iw; p->image->height = ih;
                    if (add(f->layout, padding[3], sb_scaled(f->layout, sb_border_width(&n->style, 3)), &p->image->edge_x) ||
                        add(f->layout, padding[0], sb_scaled(f->layout, sb_border_width(&n->style, 0)), &p->image->edge_y)) return -1;
                    p->image->box_width = bw; p->image->box_height = bh;
                    p->image->left = margin[3]; p->image->top = margin[0];
                    p->metrics = (sb_metrics){outer_width, outer_height, 0};
                    f->word = f->word_last = p; f->word_width = p->metrics.width;
                    if (flush_word(f)) return -1;
                }
            } else if (n->alt && text_content(f, i, n->alt)) return -1;
            reset_break_state(f);
            if (n->style.display == SB_BLOCK) {
                if (flush_word(f) || flush_line(f, false, true)) return -1;
                f->pending_space = false;
            }
        } else if (!strcmp(n->tag, "wbr") && n->style.display == SB_INLINE) {
            /* End the current unbreakable run without adding a space. The
             * next run wraps only if it does not fit on the current line. */
            if (!n->style.pre && !n->style.nowrap) {
                if (flush_word(f)) return -1;
                reset_break_state(f);
            }
            if (((n->id && *n->id) || (n->name && *n->name)) && marker(f, i)) return -1;
        } else if (!strcmp(n->tag, "br")) {
            int above = 0, below = 0;
            if (flush_word(f)) return -1;
            if (((n->id && *n->id) || (n->name && *n->name)) && marker(f, i)) return -1;
            if (break_extents(f, i, &above, &below)) return -1;
            merge_inline(f, above, below);
            if (flush_line(f, true, true)) return -1;
            f->y = clear_y(f->floats, n->style.clear_side, f->y);
            f->pending_space = false;
            reset_break_state(f);
        } else if (n->style.display == SB_BLOCK) {
            if (flush_word(f) || flush_line(f, false, true)) return -1;
            f->pending_space = false;
            reset_break_state(f);
            {
                bool item = list && !strcmp(n->tag, "li");
                int indent = item ? gutter : 0;
                int item_x;
                char label[32];
                const char *mark = NULL;
                if (item) {
                    if (ordered) {
                        if (ordered_label(f->layout, n, &ordinal, direction, label, sizeof label)) return -1;
                        mark = label;
                    } else mark = "-";
                }
                if (add(f->layout, f->x, indent, &item_x) ||
                    positioned_block(f, i, item_x, f->width - indent, mark, indent)) return -1;
                if (n->style.position != SB_ABSOLUTE) f->first_line = false;
            }
        } else {
            if (((n->id && *n->id) || (n->name && *n->name)) &&
                empty_inline(f->doc, i) && marker(f, i)) return -1;
            inline_strut state = {.parent = f->inline_top, .node = i};
            state.has_explicit = n->style.line_kind != SB_LINE_NORMAL ||
                                 (state.parent && state.parent->has_explicit);
            f->inline_top = &state;
            int result = children(f, i);
            f->inline_top = state.parent;
            if (result) return -1;
        }
    }
    return 0;
}
static int resolved_size(sb_layout *l, int value, int available, int *out) {
    int64_t size;
    if (value == INT_MIN) size = 0;
    else if (value < 0) size = (int64_t)available * -(int64_t)value / 100;
    else size = sb_scaled(l, value);
    if (size > INT_MAX) return error(l, "layout coordinate overflow");
    *out = (int)size;
    return 0;
}
typedef struct flex_item flex_item;
struct flex_item {
    block_geometry box;
    int bottom;
    int base, raw, extra, delay, delta;
    bounds limits;
    uint64_t weight;
    signed char violation;
    bool active;
    bool stretch;
    int relayout_width;
    bool auto_top, auto_bottom;
    sb_item_align align;
    size_t first, after, node;
    flex_item *next;
};
/* Divide amount * prefix by total, retaining the remainder for ties.
 * prefix <= total, so the quotient fits even when the product does not. */
static uint64_t weighted_share(uint64_t amount, uint64_t prefix, uint64_t total, uint64_t *rest) {
    if (!amount || prefix <= UINT64_MAX / amount) {
        *rest = amount * prefix % total;
        return amount * prefix / total;
    }
    uint64_t quotient = 0, remainder = 0;
    for (uint64_t bit = UINT64_C(1) << 63; bit; bit >>= 1) {
        quotient *= 2;
        if (remainder >= total - remainder) { remainder -= total - remainder; ++quotient; }
        else remainder += remainder;
        if (amount & bit) {
            if (remainder >= total - prefix) { remainder -= total - prefix; ++quotient; }
            else remainder += prefix;
        }
    }
    *rest = remainder;
    return quotient;
}
static int flex_proportion(int amount, uint64_t prefix, uint64_t total) {
    uint64_t remainder;
    uint64_t quotient = weighted_share(amount, prefix, total, &remainder);
    if (remainder >= total / 2 + total % 2) ++quotient;
    return (int)quotient;
}
/* Snap a half-pixel center toward the greater physical coordinate.
 * C division already rounds a negative half toward zero. */
static int64_t centered_offset(int64_t spare) {
    return spare / 2 + (spare > 0 && spare % 2);
}
/* Re-solve automatic margins after min/max constraints. A lone auto
 * start margin can absorb a deficit on either axis. With two auto
 * margins, inline overflow in LTR instead goes to the right margin. */
static int64_t inset_margin(const sb_layout *l, const sb_style *s, bool vertical, int basis,
                            int near_edge, int far_edge, int64_t spare) {
    unsigned start = vertical ? 0 : 3, end = vertical ? 2 : 1;
    if (s->margin[start] != SB_MARGIN_AUTO) return 0;
    int64_t a = (s->inset_percent & (1u << start)) ?
        signed_length_exact(l, s->inset[start], basis) - (int64_t)near_edge * 10000 : 0;
    int64_t b = (s->inset_percent & (1u << end)) ?
        signed_length_exact(l, s->inset[end], basis) - (int64_t)far_edge * 10000 : 0;
    /* Keep the start edge when opposing insets cross. The end then
     * coincides with the start, including its fractional residue. */
    int64_t gap = (int64_t)basis - near_edge - far_edge;
    if (gap * 10000 < a + b) {
        spare -= gap;
        b = -a;
    }
    if (s->margin[end] != SB_MARGIN_AUTO) return spare;
    if (!vertical && spare <= 0) return 0;
    return snap_edge(spare * 10000 + a - b);
}
/* Cumulative offsets distribute rounding error without changing the total. */
static int justify_offset(sb_justify value, int spare, size_t count, size_t index) {
    uint64_t n = count, i = index;
    if (!spare || !count) return 0;
    switch (value) {
    case SB_JUSTIFY_RIGHT:
    case SB_JUSTIFY_FLEX_END:
    case SB_JUSTIFY_END: return spare;
    case SB_JUSTIFY_CENTER: return (int)centered_offset(spare);
    case SB_JUSTIFY_BETWEEN:
        return count > 1 ? flex_proportion(spare, i, n - 1) : 0;
    case SB_JUSTIFY_AROUND:
        return flex_proportion(spare, 2 * i + 1, 2 * n);
    case SB_JUSTIFY_EVENLY:
        return flex_proportion(spare, i + 1, n + 1);
    default: return 0;
    }
}
/* Keep the DOM immutable during reflow. Most sibling lists already follow
 * CSS order, so allocate a sorted traversal only after finding an inversion.
 * Equal values keep their original sibling order, including signed extremes. */
static int compare_items(const void *a, const void *b) {
    const ordered_item *x = a, *y = b;
    if (x->order != y->order) return x->order < y->order ? -1 : 1;
    return (x->source > y->source) - (x->source < y->source);
}
/* Out-of-flow children paint as if their order were zero (CSS Display 3). */
static int item_order(const sb_node *node) {
    return node->style.position == SB_ABSOLUTE ? 0 : node->style.order;
}
static int prepare_items(flow *f, const sb_node *parent) {
    size_t count = 0;
    int last = INT_MIN;
    bool sorted = true;
    for (size_t i = parent->first; i; i = f->doc->nodes[i].next) {
        const sb_node *n = &f->doc->nodes[i];
        if (n->style.display == SB_NONE) continue;
        ++count;
        if (!n->tag) continue;
        if (n->style.position == SB_ABSOLUTE) f->absolute_cursor = parent->first;
        int order = item_order(n);
        if (order < last) sorted = false;
        last = order;
    }
    if (sorted) return 0;
    if (count > SIZE_MAX / sizeof *f->items) return error(f->layout, "too many ordered items");
    f->items = sb_alloc(&f->layout->arena, count * sizeof *f->items);
    if (!f->items) return -1;
    for (size_t i = parent->first; i; i = f->doc->nodes[i].next) {
        const sb_node *n = &f->doc->nodes[i];
        if (n->style.display == SB_NONE) continue;
        size_t index = f->item_count++;
        f->items[index] = (ordered_item){i, index, item_order(n)};
    }
    qsort(f->items, count, sizeof *f->items, compare_items);
    if (f->absolute_cursor) f->absolute_cursor = 1;
    f->layout->reordered = true;
    return 0;
}
/* A cursor is either a sibling node or a one-based position in the sorted list. */
static size_t first_item(const flow *f, const sb_node *parent) {
    return f->items ? 1 : parent->first;
}
static size_t next_item(const flow *f, size_t cursor) {
    if (!f->items) return f->doc->nodes[cursor].next;
    return cursor < f->item_count ? cursor + 1 : 0;
}
static size_t item_node(const flow *f, size_t cursor) {
    return f->items ? f->items[cursor - 1].node : cursor;
}
/* Sizing skips positioned children. Emit them between the corresponding
 * in-flow command ranges so equal-z layers keep their paint and hit order.
 * A zero stop drains the tail, including an all-positioned container. */
static int absolute_before(flow *f, size_t stop) {
    while (f->absolute_cursor) {
        size_t pos = f->absolute_cursor, i = item_node(f, pos);
        f->absolute_cursor = next_item(f, pos);
        if (i == stop) break;
        const sb_style *s = &f->doc->nodes[i].style;
        if (s->display != SB_NONE && s->position == SB_ABSOLUTE &&
            positioned_block(f, i, f->x, f->width, NULL, 0)) return -1;
    }
    return 0;
}
static bool simple_intrinsic_text(const sb_document *, const sb_node *);
static int intrinsic_text_widths(flow *f, const sb_node *item, int *min, int *max) {
    const sb_style *s = &item->style;
    size_t root = (size_t)(item - f->doc->nodes), length = 0;
    sb_arena scratch = {.view = f->layout->arena.view};
    for (size_t i = item->first; i; i = sb_next_node(f->doc, root, i)) {
        const sb_node *n = &f->doc->nodes[i];
        if (!n->tag) {
            size_t part = strlen(n->text);
            if (part > SIZE_MAX - length - 1) return error(f->layout, "intrinsic text overflow");
            length += part;
        }
    }
    char *text = sb_alloc(&scratch, length + 1), *end = text;
    if (text) {
        for (size_t i = item->first; i; i = sb_next_node(f->doc, root, i)) {
            const sb_node *n = &f->doc->nodes[i];
            if (!n->tag) {
                size_t part = strlen(n->text);
                memcpy(end, n->text, part);
                end += part;
            }
        }
        *end = 0;
    }
    int minimum = 0, maximum = 0, result = -1;
    sb_metrics space;
    if (!text || measure(f->layout, s->font_size, " ", &space)) goto done;
    bool seen = false;
    while (*text) {
        while (whitespace((unsigned char)*text)) ++text;
        if (!*text) break;
        char *word = text;
        while (*text && !whitespace((unsigned char)*text)) ++text;
        if (*text) *text++ = 0;
        sb_metrics m;
        if (measure(f->layout, s->font_size, word, &m) ||
            (seen && add(f->layout, maximum, space.width, &maximum)) ||
            add(f->layout, maximum, m.width, &maximum)) goto done;
        if (m.width > minimum) minimum = m.width;
        seen = true;
    }
    *min = s->nowrap ? maximum : minimum;
    *max = maximum;
    result = 0;
done:
    sb_release(&scratch);
    return result;
}
static bool intrinsic_width(const sb_style *s) {
    return s->min_content_width || s->max_content_width;
}
/* Bound flex-card intrinsic measurement to ordinary fixed-size or simple
 * text blocks and isolated loaded images. Cyclic sizes, floats, controls
 * and complex descendants keep the existing fallback. */
static bool simple_block_children(const sb_document *doc, const sb_node *item) {
    if (item->style.grid || item->style.flex_row || item->style.flex_column) return false;
    bool found = false, inline_image = false;
    for (size_t i = item->first; i; i = doc->nodes[i].next) {
        const sb_node *n = &doc->nodes[i];
        const sb_style *s = &n->style;
        if (!n->tag) {
            for (const char *p = n->text; *p; ++p) if (!whitespace((unsigned char)*p)) return false;
            continue;
        }
        if (s->display == SB_NONE) continue;
        bool image = !strcmp(n->tag, "img");
        bool inline_item = image && s->display == SB_INLINE;
        if (inline_item && inline_image) return false;
        if (image && (!n->pixels || n->image_width <= 0 || n->image_height <= 0 ||
                      s->height < 0 || s->min_height < 0 || s->max_height < 0 ||
                      s->padding[0] < 0 || s->padding[2] < 0)) return false;
        if ((s->display != SB_BLOCK && !inline_item) || s->position != SB_STATIC || s->float_side || s->clear_side ||
            s->grid || s->flex_row || s->flex_column || s->flex || sb_control_node(n) ||
            !strcmp(n->tag, "br") ||
            (s->width && (s->width < 0 || s->width >= SB_WIDTH_CH)) ||
            (s->min_width < 0 && s->min_width != INT_MIN) || s->min_width >= SB_WIDTH_CH ||
            (s->max_width < 0 && s->max_width != INT_MIN) || s->max_width >= SB_WIDTH_CH ||
            s->fit_content_width || s->min_content_width || s->max_content_width ||
            s->padding[1] < 0 || s->padding[3] < 0 || (s->margin_percent & 10u) ||
            s->margin[1] == SB_MARGIN_AUTO || s->margin[3] == SB_MARGIN_AUTO ||
            (!image && !s->width && !simple_intrinsic_text(doc, n)) ||
            (!image && s->width && n->first && !simple_intrinsic_text(doc, n))) return false;
        inline_image = inline_item;
        found = true;
    }
    return found;
}

/* A fixed-width block contributes its own width even when static block
 * descendants overflow it. Keep this traversal bounded and text-free. */
static bool fixed_block_children(const sb_document *doc, const sb_node *item) {
    if (simple_block_children(doc, item)) {
        bool empty = true;
        for (size_t i = item->first; i; i = doc->nodes[i].next) {
            const sb_node *n = &doc->nodes[i];
            if (!n->tag || n->style.display == SB_NONE) continue;
            if (n->first || n->style.width <= 0 || n->style.width >= SB_WIDTH_CH ||
                !strcmp(n->tag, "img")) { empty = false; break; }
        }
        if (empty) return true;
    }
    size_t root = (size_t)(item - doc->nodes), count = 0;
    bool found = false;
    for (size_t i = item->first; i; i = sb_next_node(doc, root, i)) {
        const sb_node *n = &doc->nodes[i];
        const sb_style *s = &n->style;
        if (++count > 256) return false;
        if (!n->tag) {
            for (const char *p = n->text; *p; ++p) if (!whitespace((unsigned char)*p)) return false;
            continue;
        }
        if (s->display == SB_NONE) continue;
        if (s->display != SB_BLOCK || s->position != SB_STATIC || s->z_index_set ||
            s->float_side || s->clear_side || s->grid || s->flex_row || s->flex_column ||
            s->ratio_width || sb_control_node(n) || !strcmp(n->tag, "img") ||
            (s->height < 0 && s->height != INT_MIN)) return false;
        if (n->parent != root) continue;
        if (s->width <= 0 || s->width >= SB_WIDTH_CH || s->flex ||
            (s->min_width < 0 && s->min_width != INT_MIN) || s->min_width >= SB_WIDTH_CH ||
            (s->max_width < 0 && s->max_width != INT_MIN) || s->max_width >= SB_WIDTH_CH ||
            s->fit_content_width || s->min_content_width || s->max_content_width ||
            s->padding[1] < 0 || s->padding[3] < 0 || (s->margin_percent & 10u) ||
            s->margin[1] == SB_MARGIN_AUTO || s->margin[3] == SB_MARGIN_AUTO) return false;
        found = true;
    }
    return found;
}

static int flex_item_sizes(flow *, size_t, int *, int *, flex_item *, int *, int *);
static int block_children_widths(flow *f, const sb_node *item, int *minimum, int *maximum) {
    *minimum = *maximum = 0;
    flow intrinsic = *f;
    intrinsic.width = 0;
    for (size_t i = item->first; i; i = f->doc->nodes[i].next) {
        const sb_node *n = &f->doc->nodes[i];
        int lo, hi;
        if (!n->tag || n->style.display == SB_NONE) continue;
        if (!strcmp(n->tag, "img")) {
            int width, height, padding[4], margins[4], edge, vertical;
            if (atomic_dimensions(f->layout, n, 0, -1, &width, &height) ||
                box_edges(f->layout, &n->style, 0, padding, &edge, &vertical) ||
                box_margins(f->layout, &n->style, 0, margins) ||
                nonnegative_size(f->layout, (int64_t)width + edge + margins[1] + margins[3], &lo)) return -1;
            hi = lo;
        } else if (n->style.width) {
            int extra, base;
            if (flex_item_sizes(&intrinsic, i, &extra, &base, NULL, NULL, NULL) ||
                nonnegative_size(f->layout, (int64_t)base + extra, &lo)) return -1;
            hi = lo;
        } else {
            int padding[4], margins[4], edge, vertical;
            bounds limits;
            if (intrinsic_text_widths(&intrinsic, n, &lo, &hi) ||
                box_edges(f->layout, &n->style, 0, padding, &edge, &vertical) ||
                box_margins(f->layout, &n->style, 0, margins) ||
                width_bounds(f->layout, &n->style, 0, edge, &limits)) return -1;
            lo = constrained(lo, limits);
            hi = constrained(hi, limits);
            if (nonnegative_size(f->layout, (int64_t)lo + edge + margins[1] + margins[3], &lo) ||
                nonnegative_size(f->layout, (int64_t)hi + edge + margins[1] + margins[3], &hi)) return -1;
        }
        if (lo > *minimum) *minimum = lo;
        if (hi > *maximum) *maximum = hi;
    }
    return 0;
}

/* A single flex line with definite cross size fills the container. Remove
 * the item's vertical edges and margins before transferring the size. */
static int stretched_cross_size(flow *f, const sb_style *s, int *height) {
    int padding[4], margins[4], horizontal, vertical;
    bounds limits;
    if (box_edges(f->layout, s, f->width, padding, &horizontal, &vertical) ||
        box_margins(f->layout, s, f->width, margins) ||
        nonnegative_size(f->layout, (int64_t)f->child_height - vertical - margins[0] - margins[2], height) ||
        height_bounds(f->layout, s, f->child_height, vertical, &limits)) return -1;
    *height = constrained(*height, limits);
    return 0;
}

static sb_item_align item_alignment(const sb_style *, const sb_style *);
static bool ratio_stretch(const flow *f, const sb_style *s) {
    const sb_style *container = &f->doc->nodes[f->block].style;
    return f->child_height >= 0 && !container->flex_wrap && !s->height &&
           item_alignment(container, s) == SB_ITEM_STRETCH &&
           s->margin[0] != SB_MARGIN_AUTO && s->margin[2] != SB_MARGIN_AUTO;
}

/* Flexbox §9.2 and §4.5: a definite cross size supplies the content
 * basis through the preferred ratio. Non-replaced automatic minima also
 * retain the larger intrinsic contribution, capped by a specified width. */
static int flex_ratio_widths(flow *f, const sb_style *s, int horizontal, int vertical,
                             int *minimum, int *preferred) {
    bounds cross;
    if (height_bounds(f->layout, s, f->child_height, vertical, &cross)) return -1;
    int size = -1, lo = 0, hi = INT_MAX;
    if (has_height(s->height, f->child_height)) {
        if (resolved_height(f->layout, s, s->height, f->child_height, vertical, &size)) return -1;
        if (s->border_box) size = content_limit(size, vertical);
        size = constrained(size, cross);
    } else if (ratio_stretch(f, s) && stretched_cross_size(f, s, &size)) return -1;
    if ((cross.min && aspect_transfer(f->layout, s, false, cross.min, vertical, horizontal, &lo)) ||
        (cross.max < INT_MAX && aspect_transfer(f->layout, s, false, cross.max, vertical, horizontal, &hi)))
        return -1;
    *minimum = constrained(*minimum, (bounds){lo, hi});
    if (size >= 0) {
        if (aspect_width(f->layout, s, size, f->child_height, vertical, horizontal, preferred)) return -1;
        if (*minimum < *preferred) *minimum = *preferred;
    } else *preferred = constrained(*preferred, (bounds){lo, hi});
    return 0;
}

static int grid_flex_widths(flow *, size_t, int, int *, int *);
static int flex_item_sizes(flow *f, size_t node, int *extra, int *base, flex_item *item, int *fraction,
                           int *max_contribution) {
    const sb_style *s = &f->doc->nodes[node].style;
    int edge, vertical, padding[4], margins[4];
    if (box_edges(f->layout, s, f->width, padding, &edge, &vertical) ||
        box_margins(f->layout, s, f->width, margins) ||
        signed_coordinate(f->layout, (int64_t)edge + margins[1] + margins[3], extra)) return -1;
    /* Intrinsic block measurements outside flex ignore the basis. */
    int basis = item && s->flex_basis ? s->flex_basis : s->width;
    if (basis == SB_FLEX_CONTENT) basis = 0;
    /* CSS Sizing 5.2.1. A cyclic percentage width behaves as auto
     * only for the contribution. Layout still uses the declared value. */
    if (max_contribution && basis < 0 && basis != INT_MIN) basis = 0;
    int min_content = 0, preferred = 0;
    bool auto_min = item && !s->min_width && (!s->clip_overflow || s->overflow_clip_only);
    bool grid = item && s->grid && intrinsic_width(s) && (auto_min || !basis);
    bool text = (item || max_contribution) && !grid && (auto_min || !basis) &&
                simple_intrinsic_text(f->doc, &f->doc->nodes[node]);
    bool block_children = item && (auto_min || !basis) && !grid && !text &&
                          simple_block_children(f->doc, &f->doc->nodes[node]);
    if (block_children) {
        if (block_children_widths(f, &f->doc->nodes[node], &min_content, &preferred)) return -1;
    } else if (grid) {
        int status = grid_flex_widths(f, node, vertical, auto_min ? &min_content : NULL, &preferred);
        if (status) return status;
    } else if (text && intrinsic_text_widths(f, &f->doc->nodes[node], &min_content, &preferred)) return -1;
    /* A definite height also supplies intrinsic auto-track widths. A
     * cyclic percentage width was already treated as auto above. */
    bool transferred = max_contribution && !basis && s->ratio_width &&
                       has_height(s->height, f->child_height);
    bool ratio = transferred || (item && s->ratio_width && (auto_min || !basis));
    if (ratio && flex_ratio_widths(f, s, edge, vertical, &min_content, &preferred)) return -1;
    if (!basis) {
        if (nonnegative_size(f->layout, (int64_t)f->width - *extra, base)) return -1;
        if (text || grid || block_children || ratio) {
            if (s->fit_content_width) *base = constrained(*base, (bounds){min_content, preferred});
            else if ((text || block_children) && (s->min_content_width || (max_contribution && !s->max_content_width)))
                *base = min_content;
            else *base = preferred;
        } else if (fit_auto_width(f, node, f->width, f->width, base)) return -1;
    } else {
        if (basis == INT_MIN + 1) basis = INT_MIN;
        int font = s->width_font && !(item && s->flex_basis) ? s->width_font : s->font_size;
        if (measure_width(f->layout, s, basis, f->width, edge, font, base)) return -1;
        if (s->border_box) *base = content_limit(*base, edge);
    }
    bounds limits;
    if (width_bounds(f->layout, s, f->width, edge, &limits)) return -1;
    if (max_contribution) {
        /* Likewise, a cyclic max-width supplies no upper bound. */
        if (s->max_width < 0 && s->max_width != INT_MIN) limits.max = INT_MAX;
        int upper = *base;
        if (!basis && !s->min_content_width) {
            if (text || transferred) upper = preferred;
            else if (fit_auto_width(f, node, INT_MAX, f->width, &upper)) return -1;
        }
        *max_contribution = constrained(upper, limits);
        /* Scrollable overflow suppresses the transferred automatic
         * minimum, without discarding the preferred contribution. */
        if (transferred && s->clip_overflow && !s->overflow_clip_only)
            *base = 0;
    }
    if (auto_min && min_content) {
        if (s->width) {
            int specified;
            if (resolved_width(f->layout, s, s->width, f->width, edge, &specified)) return -1;
            if (s->border_box) specified = content_limit(specified, edge);
            if (min_content > specified) min_content = specified;
        }
        limits.min = min_content < limits.max ? min_content : limits.max;
    }
    int raw = *base;
    *base = constrained(raw, limits);
    if (item) {
        item->raw = raw;
        item->limits = limits;
        if (basis < 0 && basis != INT_MIN && raw == *base) {
            int64_t exact = size_exact(f->layout, basis, f->width, false);
            if (s->border_box) exact -= (int64_t)edge * 10000;
            if (exact > 0) *fraction = (int)(exact - (int64_t)raw * 10000);
        }
    }
    return 0;
}
/* Percentage bases in an indefinite column resolve to content, even
 * when the item has a declared height. */
enum { CONTENT_BASIS = -2 };
/* Grid tracks and definite flex bases can assign a content height before
 * child layout. Use the same size for alignment and final box geometry. */
static int resolve_content_height(flow *f, const sb_style *style, int natural, int *out) {
    if (f->child_height >= 0) {
        *out = f->child_height;
        /* Non-scrollable auto minima can grow beyond the preferred ratio.
         * Retain the ratio height as the percentage basis of descendants. */
        if (f->ratio_height && f->forced_height != CONTENT_BASIS && !style->min_height &&
            (!style->clip_overflow || style->overflow_clip_only) &&
            natural > *out) {
            bounds limits;
            if (height_bounds(f->layout, style, f->height_basis, f->vertical_edges, &limits)) return -1;
            *out = constrained(natural, limits);
        }
        return 0;
    }
    sb_layout *l = f->layout;
    int height = natural, edges = f->vertical_edges;
    if (f->forced_height >= 0) height = f->forced_height;
    else if (has_height(style->height, f->height_basis) && f->forced_height != CONTENT_BASIS) {
        if (resolved_height(l, style, style->height, f->height_basis, edges, &height)) return -1;
        if (style->border_box) height = height > edges ? height - edges : 0;
    }
    bounds limits;
    if (height_bounds(l, style, f->height_basis, edges, &limits)) return -1;
    f->raw_height = height;
    *out = constrained(height, limits);
    return 0;
}
static bool definite_height(const flow *f, const sb_style *s) {
    return f->forced_height >= 0 || (has_height(s->height, f->height_basis) && f->forced_height != CONTENT_BASIS);
}

/* Intrinsic measurement resolves a cyclic percentage against zero. The
 * fixed term still contributes. Grid resolves both terms again at layout. */
static int64_t gap_exact(const sb_layout *l, int value, bool percent, int basis) {
    if (basis < 0) basis = 0;
    if (!percent && sb_gap_fraction(value))
        return (int64_t)(value - SB_GAP_FRACTION) * (l->zoom ? l->zoom : 100) * 100 / SB_GAP_SCALE;
    if (value <= -SB_CALC_BASE && percent) return size_exact(l, value, basis, false);
    return (int64_t)value * (percent ? basis : (l->zoom ? l->zoom : 100)) * 100;
}
static int gap_pixels(sb_layout *l, int value, bool percent, int basis, int *out) {
    if (value < 0 && (!percent || value > -SB_CALC_BASE || value == INT_MIN))
        return error(l, "invalid layout gap");
    if (!percent && !sb_gap_fraction(value)) {
        *out = sb_scaled(l, value);
        return 0;
    }
    int64_t n = gap_exact(l, value, percent, basis);
    if (n < 0) return error(l, "invalid calculated gap");
    return signed_coordinate(l, value < 0 || sb_gap_fraction(value) ? snap_length(n, false) : n / 10000, out);
}
static int resolve_gaps(flow *f, const sb_style *s) {
    if (gap_pixels(f->layout, s->gap, s->gap_percent, f->width, &f->column_gap)) return -1;
    return gap_pixels(f->layout, s->row_gap, s->row_gap_percent, f->child_height, &f->row_gap);
}
static int stretch_row_item(sb_layout *l, const block_geometry *box, int delta) {
    size_t b = box->border_first;
    if (add(l, l->commands[box->clip].h, delta, &l->commands[box->clip].h)) return -1;
    if (box->fill != SIZE_MAX && add(l, l->commands[box->fill].h, delta,
                                     &l->commands[box->fill].h)) return -1;
    if (b != SIZE_MAX &&
        (add(l, l->commands[b + 1].h, delta, &l->commands[b + 1].h) ||
         signed_coordinate(l, (int64_t)l->commands[b + 2].y + delta, &l->commands[b + 2].y) ||
         add(l, l->commands[b + 3].h, delta, &l->commands[b + 3].h))) return -1;
    return 0;
}
static sb_item_align item_alignment(const sb_style *container, const sb_style *item) {
    return item->align_self == SB_ITEM_AUTO ? container->align_items : item->align_self;
}
/* With both insets auto, a flex child is aligned as a sole fixed-size
 * item. Flex-relative keywords follow reversal, physical ones do not. */
static int64_t static_main(const sb_style *s, int64_t spare) {
    switch (s->justify_content) {
    case SB_JUSTIFY_LEFT: case SB_JUSTIFY_START: return 0;
    case SB_JUSTIFY_RIGHT: return s->flex_column ? 0 : spare;
    case SB_JUSTIFY_END: return spare;
    case SB_JUSTIFY_FLEX_END: return s->flex_reverse ? 0 : spare;
    case SB_JUSTIFY_CENTER: case SB_JUSTIFY_AROUND: case SB_JUSTIFY_EVENLY:
        return centered_offset(spare);
    default: return s->flex_reverse ? spare : 0;
    }
}
static int64_t static_align(sb_item_align align, int64_t spare, bool reverse) {
    switch (align) {
    case SB_ITEM_START: return 0;
    case SB_ITEM_END: return spare;
    case SB_ITEM_CENTER: return centered_offset(spare);
    case SB_ITEM_FLEX_END: return reverse ? 0 : spare;
    default: return reverse ? spare : 0;
    }
}
/* The item was laid out at row top, and bottom includes its margins. */
static int align_row_item(flow *f, flex_item *item, int end) {
    int64_t spare = (int64_t)end - item->bottom;
    int64_t delta = 0;
    if (item->auto_top || item->auto_bottom) {
        if (spare > 0 && item->auto_top)
            delta = item->auto_bottom ? spare / 2 : spare;
    } else if (item->stretch && spare > 0) {
        if (spare > INT_MAX) return error(f->layout, "alignment overflow");
        if (stretch_row_item(f->layout, &item->box, (int)spare)) return -1;
        const sb_node *n = &f->doc->nodes[item->node];
        if (f->doc->nodes[f->block].style.flex_row &&
            n->tag && !strcmp(n->tag, "img") && n->pixels) {
            for (size_t i = item->first; i < item->after; ++i) {
                sb_command *c = &f->layout->commands[i];
                if (c->node == item->node && c->op == SB_IMAGE &&
                    add(f->layout, c->h, (int)spare, &c->h)) return -1;
            }
        }
        return 0;
    } else if (item->align == SB_ITEM_END || item->align == SB_ITEM_FLEX_END) delta = spare;
    else if (item->align == SB_ITEM_CENTER) delta = centered_offset(spare);
    return delta ? translate_commands(f->layout, item->first, item->after, 0, delta) : 0;
}
/* Automatic text bases use the same metrics as fit-content. */
static bool simple_intrinsic_text(const sb_document *doc, const sb_node *n) {
    const sb_style *s = &n->style;
    if (!n->first || s->pre || s->pre_line || s->text_indent || s->overflow_wrap ||
        s->grid || s->flex_row) return false;
    size_t root = (size_t)(n - doc->nodes);
    for (size_t i = n->first; i; i = sb_next_node(doc, root, i)) {
        const sb_node *child = &doc->nodes[i];
        if (!child->tag) {
            for (const unsigned char *p = (const unsigned char *)child->text; *p; ++p)
                if (*p >= 128) return false;
        } else {
            const sb_style *c = &child->style;
            if (strcmp(child->tag, "span") || c->display != SB_INLINE || c->position != SB_STATIC ||
                c->float_side || c->font_size != s->font_size || c->pre || c->pre_line ||
                c->nowrap != s->nowrap || c->overflow_wrap || c->border ||
                c->padding[1] || c->padding[3] || c->margin[1] || c->margin[3]) return false;
        }
    }
    return true;
}
/* Only visible in-flow content contributes to the automatic base. */
static bool zero_intrinsic_content(const sb_document *doc, size_t node) {
    size_t i;
    for (i = doc->nodes[node].first; i; i = doc->nodes[i].next) {
        const sb_node *n = &doc->nodes[i];
        const char *s;
        if (n->style.display == SB_NONE || n->style.position == SB_ABSOLUTE) continue;
        if (n->tag) return false;
        for (s = n->text; *s; ++s) if (!whitespace((unsigned char)*s)) return false;
    }
    return true;
}
/* Reversing an axis preserves the order established before line breaking. */
typedef struct flex_line flex_line;
struct flex_line {
    size_t count;
    int64_t fixed;
    uint64_t auto_margins;
    int cross_size;
    int distributed_spare;
    bool distributed;
    flex_item *items;
    flex_line *next;
};

typedef struct {
    flex_item *item;
    int amount;
    bool start;
} flex_threshold;

/* Compare nonnegative ratios without cross-multiplying a scaled shrink
 * weight by a CSS size. Invert the remainders when integer parts tie. */
static int ratio_order(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    int direction = 1;
    for (;;) {
        uint64_t x = a / b, y = c / d;
        if (x != y) return x < y ? -direction : direction;
        a %= b;
        c %= d;
        if (!a || !c) return a == c ? 0 : a ? direction : -direction;
        uint64_t t = a; a = b; b = t;
        t = c; c = d; d = t;
        direction = -direction;
    }
}
static int threshold_order(const void *a, const void *b) {
    const flex_threshold *x = a, *y = b;
    return ratio_order(x->amount, x->item->weight, y->amount, y->item->weight);
}

static int line_factor(const flow *f, const flex_item *item, bool grow) {
    const sb_style *s = &f->doc->nodes[item->node].style;
    return grow ? s->flex : s->flex_shrink;
}

/* CSS Flexbox §9.7. When a factor is fractional, freezing one item can
 * change the fraction of the initial space requested by the remaining
 * items. Measure all changes as positive distances from the raw basis,
 * including shrinkage. Keep the direction separate until assigning sizes. */
static int fractional_lengths(flow *f, const flex_line *line, int *spare) {
    bool grow = *spare > 0;
    int initial = grow ? *spare : -*spare;
    bool round_up = grow != f->doc->nodes[f->block].style.flex_reverse;
    for (flex_item *i = line->items; i; i = i->next) {
        int factor = line_factor(f, i, grow);
        i->delay = grow ? i->base - i->raw : i->raw - i->base;
        if (!factor || i->delay < 0) continue;
        if (add(f->layout, initial, i->delay, &initial)) return -1;
        i->active = true;
        i->weight = grow ? (unsigned)factor : (uint64_t)factor * i->raw;
    }

    int remaining = initial;
    /* A pass freezes at least one item. Bound rescanning on long lines
     * with a different constraint on each successive item. */
    size_t scans = 0;
    for (;;) {
        if (++scans > 64 && scans > 1048576 / line->count)
            return error(f->layout, "flex distribution work limit");
        uint64_t total = 0;
        int factors = 0;
        for (flex_item *i = line->items; i; i = i->next) if (i->active) {
            if (total > UINT64_MAX - i->weight) return error(f->layout, "flex weight overflow");
            total += i->weight;
            if (factors < SB_FLEX_ONE) factors += line_factor(f, i, grow);
        }
        if (!total) break;
        /* The partial-fill test uses unscaled factors even for shrinking.
         * Only the distribution weights include the inner base size. */
        uint64_t amount = (uint64_t)remaining * SB_FLEX_ONE;
        if (factors < SB_FLEX_ONE && (uint64_t)initial * factors < amount)
            amount = (uint64_t)initial * factors;

        uint64_t pinned = 0, weights = 0;
        for (flex_item *i = line->items; i; i = i->next) if (i->active && i->weight) {
            int max = i->limits.max < i->limits.min ? i->limits.min : i->limits.max;
            int end = grow ? max - i->raw : i->raw - i->limits.min;
            i->violation = 0;
            if (ratio_order((uint64_t)i->delay * SB_FLEX_ONE, i->weight, amount, total) > 0)
                i->violation = 1;
            else if (ratio_order((uint64_t)end * SB_FLEX_ONE, i->weight, amount, total) < 0)
                i->violation = -1;
            if (i->violation) {
                int bound = i->violation > 0 ? i->delay : end;
                i->delta = grow ? bound - i->delay : i->delay - bound;
                pinned += bound;
                weights += i->weight;
            }
        }
        /* Compare the sum of the clamped distances with their exact
         * combined share. Rounding individual items can freeze the wrong
         * side when minimums and maximums both apply. */
        int side = !weights ? 0 : pinned > (unsigned)remaining ? 1 :
            ratio_order(pinned * SB_FLEX_ONE, weights, amount, total);
        if (side) {
            for (flex_item *i = line->items; i; i = i->next)
                if (i->active && i->violation == side) {
                    i->active = false;
                    remaining -= i->delay + (grow ? i->delta : -i->delta);
                }
            continue;
        }

        uint64_t prefix = 0;
        int allocated = 0;
        for (flex_item *i = line->items; i; i = i->next) if (i->active && !i->violation) {
            prefix += i->weight;
            uint64_t rest, ticks = weighted_share(amount, prefix, total, &rest);
            /* Snap the cumulative edge toward the greater physical
             * coordinate on an exact half, including reversed axes. */
            int through = (int)((ticks + SB_FLEX_ONE / 2 - (!round_up && !rest)) / SB_FLEX_ONE);
            int share = through - allocated - i->delay;
            i->delta = grow ? share : -share;
            allocated = through;
        }
        break;
    }
    for (flex_item *i = line->items; i; i = i->next) *spare -= i->delta;
    return 0;
}

/* Line breaking uses clamped sizes, but flexing starts at raw bases.
 * Sweep in increasing pixels per unit weight. A bound can delay when an
 * item joins the distribution, or stop its share at a finite size.
 * Crossing each bound once avoids rescanning the line after each freeze. */
static int flex_lengths(flow *f, const flex_line *line, int *spare) {
    if (!*spare) return 0;
    if (*spare == INT_MIN) return error(f->layout, "flex deficit overflow");
    bool grow = *spare > 0;
    for (flex_item *i = line->items; i; i = i->next)
        if (line_factor(f, i, grow) % SB_FLEX_ONE) return fractional_lengths(f, line, spare);
    int amount = grow ? *spare : -*spare;
    uint64_t total = 0;
    size_t count = 0;
    flex_threshold *events = NULL;
    for (flex_item *item = line->items; item; item = item->next) {
        int factor = line_factor(f, item, grow) / SB_FLEX_ONE;
        int max = item->limits.max < item->limits.min ? item->limits.min : item->limits.max;
        int room = grow ? max - item->base : item->base - item->limits.min;
        item->weight = grow ? (unsigned)factor : (uint64_t)factor * item->raw;
        if (!room || !item->weight) continue;
        item->delay = grow ? item->base - item->raw : item->raw - item->base;
        if (item->delay || !grow || max < INT_MAX) {
            if (!events) {
                if (line->count > SIZE_MAX / 2 / sizeof *events)
                    return error(f->layout, "too many flex items");
                events = sb_alloc(&f->layout->arena, 2 * line->count * sizeof *events);
                if (!events) return -1;
            }
            if (item->delay)
                events[count++] = (flex_threshold){item, item->delay, true};
            if (!grow || max < INT_MAX)
                events[count++] = (flex_threshold){item, item->delay + room, false};
        }
        if (!item->delay) {
            if (total > UINT64_MAX - item->weight) return error(f->layout, "flex weight overflow");
            total += item->weight;
            item->active = true;
        }
    }
    if (count) qsort(events, count, sizeof *events, threshold_order);
    for (size_t i = 0; i < count && amount; ++i) {
        const flex_threshold *e = &events[i];
        flex_item *item = e->item;
        if (total && ratio_order(e->amount, item->weight, amount, total) > 0) break;
        item->active = e->start;
        if (e->start) {
            if (total > UINT64_MAX - item->weight) return error(f->layout, "flex weight overflow");
            total += item->weight;
            if (add(f->layout, amount, e->amount, &amount)) return -1;
        } else {
            total -= item->weight;
            amount -= e->amount;
            item->delta = grow ? e->amount - item->delay : item->delay - e->amount;
        }
    }
    *spare = total ? 0 : grow ? amount : -amount;
    uint64_t prefix = 0;
    int allocated = 0;
    bool round_up = grow != f->doc->nodes[f->block].style.flex_reverse;
    for (flex_item *item = line->items; item; item = item->next) {
        if (!item->active) continue;
        prefix += item->weight;
        /* Round the physical edge, just as for fractional factors.
         * Measuring the complementary share reverses the tie direction. */
        int through = round_up ? flex_proportion(amount, prefix, total) :
                                 amount - flex_proportion(amount, total - prefix, total);
        int share = through - allocated - item->delay;
        item->delta = grow ? share : -share;
        allocated = through;
    }
    return 0;
}

/* Convert physical start/end to distances from the flex axis origin. */
static sb_justify flex_distribution(sb_justify value, bool reverse) {
    if (value == SB_JUSTIFY_LEFT) value = SB_JUSTIFY_START;
    if (value == SB_JUSTIFY_RIGHT) value = SB_JUSTIFY_END;
    if (reverse && value == SB_JUSTIFY_START) return SB_JUSTIFY_END;
    if (reverse && value == SB_JUSTIFY_END) return SB_JUSTIFY_START;
    return value;
}

/* Positional end and center can overflow. Space distribution falls back
 * to the line origin once there is no positive space left. */
static int content_offset(sb_justify mode, int spare, size_t count, size_t index, bool reverse) {
    if (mode == SB_JUSTIFY_CENTER)
        return (int)(reverse ? -centered_offset(-(int64_t)spare) : centered_offset(spare));
    /* For symmetric distributions, round the physical offset before
     * reflecting it into the reversed axis. A single space-between item
     * still starts at the flex origin. */
    if (reverse && spare >= 0 && (mode == SB_JUSTIFY_AROUND || mode == SB_JUSTIFY_EVENLY ||
                                 (mode == SB_JUSTIFY_BETWEEN && count > 1)))
        return spare - justify_offset(mode, spare, count, count - 1 - index);
    if (spare >= 0) return justify_offset(mode, spare, count, index);
    if (mode == SB_JUSTIFY_END || mode == SB_JUSTIFY_FLEX_END) return spare;
    return 0;
}

static int layout_flex_line(flow *f, const sb_style *style, flex_line *line, int gap) {
    int spare;
    if (signed_coordinate(f->layout, f->width - line->fixed, &spare)) return -1;
    if (flex_lengths(f, line, &spare)) return -1;
    int cursor = 0;
    uint64_t margins_before = 0;
    bool reverse = style->flex_reverse;
    sb_justify justify = flex_distribution(style->justify_content, reverse);
    size_t placed = 0;
    for (flex_item *item = line->items; item; item = item->next, ++placed) {
        size_t i = item->node;
        const sb_node *n = &f->doc->nodes[i];
        int base, available, align;
        if (absolute_before(f, i)) return -1;
        if (add(f->layout, item->base, item->delta, &base)) return -1;
        if (placed && signed_coordinate(f->layout, (int64_t)cursor + gap, &cursor)) return -1;
        if (line->auto_margins && spare > 0) {
            if (n->style.margin[reverse ? 1 : 3] == SB_MARGIN_AUTO) ++margins_before;
            align = flex_proportion(spare, margins_before, line->auto_margins);
            if (n->style.margin[reverse ? 3 : 1] == SB_MARGIN_AUTO) ++margins_before;
        } else align = content_offset(justify, spare, line->count, placed, reverse);
        if (signed_coordinate(f->layout, (int64_t)item->extra + base, &available)) return -1;
        sb_layer *before = f->layout->layers;
        item->first = f->layout->count;
        /* Start at a nonnegative origin. Reverse overflow can legitimately
         * place the finished box to the left of the viewport. */
        int x;
        int64_t offset = (int64_t)cursor + align;
        if (signed_coordinate(f->layout, (int64_t)cursor + available, &cursor)) return -1;
        if (reverse) offset = (int64_t)f->width - offset - available;
        if (signed_coordinate(f->layout, (int64_t)f->x + (offset > 0 ? offset : 0), &x)) return -1;
        int cross = -1;
        if (n->style.ratio_width && ratio_stretch(f, &n->style) &&
            stretched_cross_size(f, &n->style, &cross)) return -1;
        if (block(f->layout, f->doc, i, x, available, f->y, &item->bottom,
                  NULL, 0, f->width, f->child_height, block_dimensions(base, cross), &item->box, NULL, f)) return -1;
        item->after = f->layout->count;
        if (offset < 0 && translate_commands(f->layout, item->first, item->after, offset, 0)) return -1;
        item->align = item_alignment(style, &n->style);
        item->auto_top = n->style.margin[0] == SB_MARGIN_AUTO; item->auto_bottom = n->style.margin[2] == SB_MARGIN_AUTO;
        item->stretch = item->align == SB_ITEM_STRETCH && !item->auto_top && !item->auto_bottom &&
                        !has_height(n->style.height, f->child_height) &&
                        !has_height(n->style.max_height, f->child_height) && before == f->layout->layers;
        if (finish_item(f, &n->style, item->first)) return -1;
        if (style->wrap_reverse) {
            if (item->align == SB_ITEM_FLEX_END) item->align = SB_ITEM_START;
            else if (item->align == SB_ITEM_FLEX_START || item->align == SB_ITEM_STRETCH)
                item->align = SB_ITEM_END;
        }
        if ((int64_t)item->bottom - f->y > line->cross_size) line->cross_size = item->bottom - f->y;
    }
    return 0;
}

static int place_column(flow *, const sb_style *, const flex_line *, int, int64_t, int);

/* Collect natural sizes before assigning each line its cross-axis slot.
 * Rows and columns share distribution, stretch, gaps and wrap reversal. */
static int position_flex_lines(flow *f, const sb_style *style, flex_line *lines,
                               size_t count, int natural, int gap, int height, int across) {
    int cursor = 0, stretched = 0;
    int extent = style->flex_column ? f->width : height;
    sb_justify mode = flex_distribution(style->align_content, style->wrap_reverse);
    int spare = extent - across;
    size_t index = 0;
    for (flex_line *line = lines; line; line = line->next, ++index) {
        int size = line->cross_size, offset = 0;
        if (!style->flex_wrap) size = extent;
        else if (mode == SB_JUSTIFY_STRETCH && spare > 0) {
            int upto = flex_proportion(spare, index + 1, count);
            if (add(f->layout, size, upto - stretched, &size)) return -1;
            stretched = upto;
        } else offset = content_offset(mode, spare, count, index, style->wrap_reverse);
        int64_t shift = (int64_t)cursor + offset;
        if (style->wrap_reverse) shift = extent - shift - size;
        if (style->flex_column) {
            if (place_column(f, style, line, height, shift, size)) return -1;
        } else {
            int target;
            if (add(f->layout, f->y, size, &target)) return -1;
            for (flex_item *item = line->items; item; item = item->next) {
                if (align_row_item(f, item, target) ||
                    (shift && translate_commands(f->layout, item->first, item->after, 0, shift))) return -1;
            }
        }
        if (add(f->layout, cursor, size, &cursor) ||
            (line->next && signed_coordinate(f->layout, (int64_t)cursor + gap, &cursor))) return -1;
    }
    return add(f->layout, f->y, natural, &f->y) ? -1 : 1;
}

static int flex_columns(flow *, const sb_node *);

/* Compare the unrounded main-axis sum to the line limit. The previous
 * line advance and each item fit in int, so 1/10000px fits in int64_t. */
static bool exceeds_line(const flex_line *line, int gap, int64_t outer, int limit,
                         int remainder, int fraction) {
    return line && (line->fixed + gap + outer - limit) * 10000 + remainder + fraction > 0;
}
/* Round the cumulative edge in physical coordinates. Each line starts
 * with zero remainder, including in reverse directions. */
static int snap_flex_size(int size, int fraction, bounds limits, bool reverse, int *remainder) {
    if (!fraction) return size;
    int sum = *remainder + fraction;
    int shift = (int)(reverse ? -snap_edge(-2 * sum) : snap_edge(2 * sum));
    int64_t adjusted = (int64_t)size + shift;
    if (adjusted < limits.min || adjusted > limits.max) return size;
    *remainder = sum - shift * 10000;
    return (int)adjusted;
}

/* Replaced layout currently cannot consume a flexed main size. Accept only
 * images whose used width cannot change during flex distribution. */
static bool fixed_flex_image(const flow *f, const sb_node *n, const sb_style *container) {
    const sb_style *s = &n->style;
    bool stretch = item_alignment(container, s) == SB_ITEM_STRETCH && !s->height;
    /* Multi-line cross sizes and max-height stretch clamps remain on
     * the existing fallback. */
    if (container->flex_column || !n->tag || strcmp(n->tag, "img") || !n->pixels ||
        n->image_width <= 0 || n->image_height <= 0 ||
        s->position != SB_STATIC || s->float_side || s->clear_side || s->flex || s->flex_basis ||
        s->width < 0 || s->width >= SB_WIDTH_CH || s->height < 0 ||
        s->min_width < 0 || s->min_width >= SB_WIDTH_CH ||
        s->max_width < 0 || s->max_width >= SB_WIDTH_CH ||
        s->min_height < 0 || s->max_height < 0 ||
        s->padding[0] < 0 || s->padding[1] < 0 ||
        s->padding[2] < 0 || s->padding[3] < 0 || s->margin_percent ||
        s->margin[0] == SB_MARGIN_AUTO || s->margin[1] == SB_MARGIN_AUTO ||
        s->margin[2] == SB_MARGIN_AUTO || s->margin[3] == SB_MARGIN_AUTO ||
        (stretch && (s->max_height ||
                     (f->child_height >= 0 && (!s->width || container->flex_wrap))))) return false;
    /* Natural size is also the automatic minimum. Specified sizes and
     * clipping may permit shrinkage, so require shrink:0 for those. */
    return !s->flex_shrink || (!s->width && !s->height && !s->min_width &&
        !s->max_width && !s->min_height && !s->max_height &&
        (!s->clip_overflow || s->overflow_clip_only));
}

/* Natural-ratio images with auto height can consume a flexed content
 * width. Percent encodings cover at most 1000%; lower values are reserved
 * for other length representations and must stay on the fallback path. */
static bool flexible_flex_image(const flow *f, const sb_node *n, const sb_style *container) {
    const sb_style *s = &n->style;
    bool stretch = item_alignment(container, s) == SB_ITEM_STRETCH;
    return !container->flex_column && n->tag && !strcmp(n->tag, "img") && n->pixels &&
        n->image_width > 0 && n->image_height > 0 && s->position == SB_STATIC &&
        !s->float_side && !s->clear_side && s->flex >= 0 &&
        (!s->flex_basis || s->flex_basis == INT_MIN || s->flex_basis == INT_MIN + 1) &&
        s->width < SB_WIDTH_CH &&
        (s->width >= 0 || s->width == INT_MIN ||
         (s->width >= -(1000 + 100000) && container->width > 0 && container->width < SB_WIDTH_CH)) &&
        !s->height && !s->min_height && !s->max_height &&
        (s->min_width >= 0 || s->min_width == INT_MIN) && s->min_width < SB_WIDTH_CH &&
        (s->max_width >= 0 || s->max_width == INT_MIN) && s->max_width < SB_WIDTH_CH &&
        !s->fit_content_width && !s->min_content_width && !s->max_content_width &&
        s->padding[0] >= 0 && s->padding[1] >= 0 && s->padding[2] >= 0 && s->padding[3] >= 0 &&
        !s->margin_percent && s->margin[0] != SB_MARGIN_AUTO && s->margin[1] != SB_MARGIN_AUTO &&
        s->margin[2] != SB_MARGIN_AUTO && s->margin[3] != SB_MARGIN_AUTO &&
        !(stretch && f->child_height >= 0 && container->flex_wrap);
}

/* Validate every child before emitting anything so an unsupported item
 * still selects ordinary block flow for the entire container. */
static int flex_children(flow *f, size_t node) {
    const sb_node *container = &f->doc->nodes[node];
    const sb_style *style = &container->style;
    int gap = f->column_gap, row_gap = f->row_gap;
    int remainder = 0;
    flex_line *lines = NULL, *line = NULL;
    flex_item **tail = NULL;
    size_t count = 0;
    if (container->tag && (!strcmp(container->tag, "ul") || !strcmp(container->tag, "ol"))) return 0;
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        size_t i = item_node(f, pos);
        const sb_node *n = &f->doc->nodes[i];
        if (n->style.display == SB_NONE) continue;
        if (!n->tag) {
            for (const char *p = n->text; *p; ++p) if (!whitespace((unsigned char)*p)) return 0;
            continue;
        }
        bool flexible_image = flexible_flex_image(f, n, style);
        bool image = flexible_image || fixed_flex_image(f, n, style);
        if ((!image && n->style.display != SB_BLOCK) ||
            sb_control_node(n) || (!image && !strcmp(n->tag, "img")) || !strcmp(n->tag, "br") ||
            n->style.flex < 0) return 0;
        if (n->style.position == SB_ABSOLUTE || style->flex_column) continue;
        if (!image && !n->style.flex_basis && !n->style.width &&
            !n->style.fit_content_width && !(n->style.grid && intrinsic_width(&n->style)) &&
            !zero_intrinsic_content(f->doc, i) &&
            !simple_intrinsic_text(f->doc, n) && !simple_block_children(f->doc, n)) return 0;
        flex_item *item = sb_alloc(&f->layout->arena, sizeof *item);
        if (!item) return -1;
        item->node = i;
        int fraction = 0;
        if (image) {
            int height, padding[4], margins[4], edge, vertical;
            if (atomic_dimensions(f->layout, n, f->width, f->child_height, &item->base, &height) ||
                box_edges(f->layout, &n->style, f->width, padding, &edge, &vertical) ||
                box_margins(f->layout, &n->style, f->width, margins) ||
                signed_coordinate(f->layout, (int64_t)edge + margins[1] + margins[3], &item->extra)) return -1;
            if (flexible_image) {
                int natural = sb_scaled(f->layout, n->image_width);
                if (f->child_height >= 0 && item_alignment(style, &n->style) == SB_ITEM_STRETCH) {
                    int cross;
                    if (stretched_cross_size(f, &n->style, &cross) ||
                        image_transfer(f->layout, n, false, cross, edge, vertical, &natural)) return -1;
                }
                int specified = natural;
                if (n->style.width) {
                    if (resolved_width(f->layout, &n->style, n->style.width, f->width, edge, &specified)) return -1;
                    if (n->style.border_box) specified = content_limit(specified, edge);
                    /* A fractional specified size can itself be the automatic
                     * minimum. Integer flex floors cannot represent that bound. */
                    if (n->style.width < 0 && n->style.width != INT_MIN && !n->style.min_width &&
                        (!n->style.clip_overflow || n->style.overflow_clip_only)) {
                        int64_t exact = (int64_t)f->width * width_hundredths(n->style.width);
                        if (n->style.border_box) exact -= (int64_t)edge * 10000;
                        if (exact > 0 && exact % 10000 && (int64_t)natural * 10000 >= exact) return 0;
                    }
                    if (natural > specified) natural = specified;
                }
                if (width_bounds(f->layout, &n->style, f->width, edge, &item->limits)) return -1;
                if (!n->style.min_width && (!n->style.clip_overflow || n->style.overflow_clip_only))
                    item->limits.min = natural < item->limits.max ? natural : item->limits.max;
                item->raw = n->style.flex_basis ? 0 : specified;
                item->base = constrained(item->raw, item->limits);
                if (!n->style.flex_basis && n->style.width < 0 && n->style.width != INT_MIN &&
                    item->raw == item->base) {
                    int64_t exact = (int64_t)f->width * width_hundredths(n->style.width);
                    if (n->style.border_box) exact -= (int64_t)edge * 10000;
                    if (exact > 0) fraction = (int)(exact - (int64_t)item->raw * 10000);
                }
            } else {
                item->raw = item->base;
                item->limits = (bounds){item->base, item->base};
            }
        } else {
            int status = flex_item_sizes(f, i, &item->extra, &item->base, item, &fraction, NULL);
            if (status) return status < 0 ? -1 : 0;
        }
        /* Break on the unrounded sum. Two halves of an odd width fit
         * exactly, even when each item would round up in isolation. */
        int64_t outer = (int64_t)item->extra + item->base;
        if (!line || (style->flex_wrap && exceeds_line(line, gap, outer, f->width, remainder, fraction))) {
            remainder = 0;
            flex_line *next = sb_alloc(&f->layout->arena, sizeof *next);
            if (!next) return -1;
            if (line) line->next = next;
            else lines = next;
            line = next;
            tail = &line->items;
            ++count;
        }
        if (fraction) {
            item->base = item->raw = snap_flex_size(item->base, fraction, item->limits,
                                                   style->flex_reverse, &remainder);
            outer = (int64_t)item->extra + item->base;
        }
        if (line->count >= (UINT64_MAX - 1) / 2) return error(f->layout, "flex row too large");
        *tail = item; tail = &item->next;
        line->fixed += outer + (line->count ? gap : 0);
        if (line->fixed > INT_MAX || line->fixed < INT_MIN)
            return error(f->layout, "flex row too large");
        line->auto_margins += (n->style.margin[3] == SB_MARGIN_AUTO) + (n->style.margin[1] == SB_MARGIN_AUTO);
        ++line->count;
    }
    if (style->flex_column) return flex_columns(f, container);
    int natural = 0;
    for (line = lines; line; line = line->next) {
        if (layout_flex_line(f, style, line, gap) ||
            add(f->layout, natural, line->cross_size, &natural) ||
            (line->next && add(f->layout, natural, row_gap, &natural))) return -1;
    }
    int height;
    if (resolve_content_height(f, style, natural, &height)) return -1;
    return position_flex_lines(f, style, lines, count, natural, row_gap, height, natural);
}
/* Constraints and cyclic row gaps require a second pass. Store rows in reverse so each
 * can be prepended in constant time. The item ranges keep document order. */
typedef struct grid_row grid_row;
struct grid_row {
    grid_row *previous;
    size_t count;
    int top, end;
    flex_item items[];
};
/* Relative grid items use their individual grid areas. Wait until
 * implicit rows have received their share of any extra height. */
static int align_grid_item(flow *f, flex_item *item, int top, int end) {
    const sb_style *s = &f->doc->nodes[item->node].style;
    if (align_row_item(f, item, end)) return -1;
    if (s->position != SB_RELATIVE) return 0;
    return relative_offsets(f->layout, s, item->first, item->after, item->base, end - top);
}

typedef struct {
    int start, size;
    /* Signed 1/64px remainders relative to the snapped grid lines. */
    int8_t near_offset, far_offset;
} grid_span;
typedef struct {
    grid_span local[SB_GRID_COLUMNS], *spans;
    bounds *contributions; /* Immutable across intrinsic and final sizing passes. */
    int *outer_minimum;
    int count, extent, leading;
    bool auto_floor, intrinsic_minimum;
} grid_axis;

/* Explicit tracks fit inline. Allocate only when the actual number of
 * tracks exceeds the template limit, never for an unused pattern. */
static int grid_axis_init(sb_layout *l, grid_axis *axis, size_t count, int leading) {
    if (count >= INT_MAX || count > SIZE_MAX / sizeof(grid_span))
        return error(l, "too many grid tracks");
    axis->count = (int)count;
    axis->leading = leading;
    axis->contributions = NULL;
    axis->outer_minimum = NULL;
    axis->auto_floor = axis->intrinsic_minimum = false;
    axis->spans = count <= SB_GRID_COLUMNS ? axis->local :
                  sb_alloc(&l->arena, count * sizeof(grid_span));
    return axis->spans ? 0 : -1;
}

/* Keep alignment in track units until both physical edges are known. */
static int64_t grid_offset(sb_justify mode, int64_t spare, int count, int index) {
    uint64_t rest;
    switch (mode) {
    case SB_JUSTIFY_RIGHT: case SB_JUSTIFY_FLEX_END: case SB_JUSTIFY_END: return spare;
    case SB_JUSTIFY_CENTER: return spare / 2;
    case SB_JUSTIFY_BETWEEN: return count > 1 ? (int64_t)weighted_share(spare, index, count - 1, &rest) : 0;
    case SB_JUSTIFY_AROUND: {
        /* Half a share at each edge, one identical share between tracks.
         * Compute the share once so an indivisible gap stays uniform. */
        int64_t share = spare / count;
        return share / 2 + share * index;
    }
    case SB_JUSTIFY_EVENLY: return (int64_t)weighted_share(spare, index + 1, count + 1, &rest);
    default: return 0;
    }
}

static bool flexible_track(int track) {
    return track >= 0 && track < SB_GRID_PERCENT;
}

/* CSS Grid 11.7.1. A track held at its minimum consumes space but no
 * longer contributes to the factor sum. Removing it may put another
 * track below its minimum. Each retry freezes at least one more track. */
static unsigned grid_flex(const int32_t *tracks, const int64_t *bases, int count,
                          int64_t *remaining, uint64_t *total) {
    unsigned frozen = 0;
    *total = 0;
    for (int i = 0; i < count; ++i)
        if (flexible_track(tracks[i])) *total += tracks[i];
    for (;;) {
        uint64_t space = *remaining > 0 ? (uint64_t)*remaining : 0;
        uint64_t denominator = *total < SB_FLEX_ONE ? SB_FLEX_ONE : *total;
        unsigned before = frozen;
        for (int i = 0; i < count; ++i) {
            int weight = tracks[i];
            if (!flexible_track(weight) || (frozen & (1u << i))) continue;
            if (!weight || (bases[i] && ratio_order(space, denominator, bases[i], weight) < 0)) {
                *remaining -= bases[i];
                *total -= weight;
                frozen |= 1u << i;
            }
        }
        if (before == frozen) return frozen;
    }
}

/* Keep gaps in 1/10000px and resolve fixed and percentage track lengths
 * to 1/64px before adding them. Their common unit is 1/40000px. */
enum { GRID_UNITS = 40000 };
/* Grid 6.6 limits the content-based part of an automatic minimum.
 * A specified size, minimum, margin or border can still force the
 * item above that ceiling. Retain these floors across both passes. */
static int grid_outer_minimum(sb_layout *l, grid_axis *axis, int i, int minimum) {
    if (minimum <= 0) return 0;
    if (!axis->outer_minimum) {
        axis->outer_minimum = sb_alloc(&l->arena, (size_t)axis->count * sizeof(int));
        if (!axis->outer_minimum) return -1;
    }
    if (minimum > axis->outer_minimum[i]) axis->outer_minimum[i] = minimum;
    return 0;
}

static int64_t grid_capped_minimum(const grid_axis *axis, int i, int64_t lower, int64_t cap) {
    if (lower > cap) lower = cap;
    if (axis->outer_minimum) {
        int64_t floor = (int64_t)axis->outer_minimum[i] * GRID_UNITS;
        if (floor > lower) lower = floor;
    }
    return lower;
}

static int64_t grid_length(sb_layout *l, int value, int basis) {
    if (value == SB_GRID_ZERO || value == SB_GRID_AUTO) return 0;
    if (value < 0) {
        /* Apply zoom before quantizing. Even a whole CSS pixel can be
         * fractional here. Round only the accumulated edges to pixels. */
        int zoom = l->zoom ? l->zoom : 100;
        int64_t units = value <= SB_GRID_FRACTION ? SB_GRID_FRACTION - value :
                        -(int64_t)value * SB_GRID_SCALE;
        return units * zoom * 64 / (100 * SB_GRID_SCALE) * (GRID_UNITS / 64);
    }
    if (value >= SB_GRID_PERCENT && basis >= 0)
        return (int64_t)basis * (value - SB_GRID_PERCENT) * 64 / 10000 * (GRID_UNITS / 64);
    return 0;
}

/* Relative to the explicit grid, track -1 takes the last pattern
 * entry. The first trailing track independently starts at entry zero. */
static int grid_pattern_index(int track, int count, int period) {
    return track < 0 ? period - 1 - ((-1 - track) % period) : (track - count) % period;
}

static int grid_pattern(int track, int count, const int32_t *pattern, int period) {
    return pattern[grid_pattern_index(track, count, period)];
}

static int grid_track_value(int track, const int32_t *tracks, int count, const int32_t *pattern, int period) {
    if (track >= 0 && track < count) return tracks[track];
    return period ? grid_pattern(track, count, pattern, period) : SB_GRID_AUTO;
}

static int grid_track_minimum(const sb_style *s, bool row, int track) {
    int count = row ? s->grid_row_count : s->grid_count;
    if (track >= 0 && track < count) return row ? s->grid_row_min[track] : s->grid_column_min[track];
    int period = row ? s->grid_auto_row_count : s->grid_auto_column_count;
    const int32_t *pattern = row ? s->grid_auto_rows : s->grid_auto_columns;
    return period ? grid_pattern(track, count, pattern + SB_GRID_COLUMNS, period) : 0;
}

/* Resolve a fixed bound once per pattern slot. The other bound may
 * depend on the contribution of each occurrence of that slot. */
typedef struct {
    int64_t amount;
    enum { ROOM_FIXED, ROOM_CONTENT, ROOM_FLOOR, ROOM_CAP, ROOM_FIT } kind;
} grid_room;

static int64_t growth_room(const grid_axis *axis, const grid_room *room, int count, int period, int i) {
    int track = i - axis->leading;
    if (track >= 0 && track < count) return room[track].amount;
    grid_room r = period ? room[SB_GRID_COLUMNS + grid_pattern_index(track, count, period)] :
                           (grid_room){.kind = ROOM_CONTENT};
    if (r.kind == ROOM_FIXED) return r.amount;
    if (!axis->contributions) return 0;
    bounds c = axis->contributions[i];
    int64_t lower = (int64_t)c.min * GRID_UNITS, upper = (int64_t)c.max * GRID_UNITS;
    if (r.kind == ROOM_FLOOR) {
        upper = lower;
        lower = r.amount;
    } else if (r.kind == ROOM_CAP || (r.kind == ROOM_FIT && upper > r.amount))
        upper = r.amount;
    return upper > lower ? upper - lower : 0;
}

/* Grid 11.6. Fixed minmax and auto tracks share free space equally
 * until each reaches its own limit. Find the largest whole increment
 * that fits, then hand out remaining subpixel units in physical order.
 * The number of passes is bounded even with many implicit columns. */
static int64_t grid_growth(const grid_axis *axis, const grid_room *room, int count, int period,
                           int64_t *space, int64_t *extra) {
    int64_t low = 0, high = *space, used = 0;
    while (low < high) {
        int64_t trial = low + (high - low + 1) / 2, sum = 0;
        for (int i = 0; i < axis->count && sum <= *space; ++i) {
            int64_t limit = growth_room(axis, room, count, period, i);
            sum += trial < limit ? trial : limit;
        }
        if (sum > *space) high = trial - 1;
        else { low = trial; used = sum; }
    }
    if (low < *space) {
        *extra = *space - used;
        *space = 0;
    } else *space -= used;
    return low;
}

/* CSS Grid 11.7. Indefinite flexible rows share the largest contribution
 * per fr. Bases use GRID_UNITS; return intrinsic sizes in 1/64px so the
 * product of a measured height and a large factor stays representable. */
static int intrinsic_flex_rows(sb_layout *l, const int32_t *tracks, int count, const int *measured,
                               const int64_t *bases, uint64_t *sizes) {
    uint64_t numerator = 0, denominator = 1;
    for (int i = 0; i < count; ++i) {
        if (!flexible_track(tracks[i])) continue;
        int weight = tracks[i], size = measured[i];
        int64_t base = bases[i];
        if (base > (int64_t)INT_MAX * GRID_UNITS) return error(l, "grid row overflow");
        /* A sub-unit factor that cannot reach its floor when sized to
         * this item is inflexible for that contribution (Grid 11.7.1). */
        if (base / GRID_UNITS > size || !weight || (int64_t)size * weight * (GRID_UNITS / SB_FLEX_ONE) < base)
            size = (int)(base / GRID_UNITS);
        if (weight < SB_FLEX_ONE) weight = SB_FLEX_ONE;
        if (ratio_order(size, weight, numerator, denominator) > 0) {
            numerator = size;
            denominator = weight;
        }
    }
    for (int i = 0; i < count; ++i) if (flexible_track(tracks[i])) {
        uint64_t product = numerator * tracks[i];
        uint64_t size = product / denominator * 64 + product % denominator * 64 / denominator;
        uint64_t minimum = (uint64_t)bases[i] / (GRID_UNITS / 64);
        sizes[i] = size > minimum ? size : minimum;
    }
    return 0;
}

static bool grid_content_track(int value) {
    return value == SB_GRID_MIN_CONTENT || value == SB_GRID_MAX_CONTENT;
}

static bool grid_cyclic_percentage(int track, int minimum) {
    return minimum != SB_GRID_FIT && !flexible_track(track) &&
           (track >= SB_GRID_PERCENT || minimum >= SB_GRID_PERCENT);
}

/* A cyclic percentage maximum behaves like auto during intrinsic sizing.
 * Each occurrence of a repeated track can have different content. */
static int64_t implicit_grid_size(sb_layout *l, const grid_axis *axis, const int32_t *pattern,
                                  const int64_t *sizes, int slot, int i, int basis) {
    int high = pattern[slot], low = pattern[slot + SB_GRID_COLUMNS];
    if (low == SB_GRID_FIT || grid_content_track(low) || low == SB_GRID_AUTO) {
        bounds c = axis->contributions[i];
        int64_t lower = (int64_t)c.min * GRID_UNITS;
        bool cyclic = high >= SB_GRID_PERCENT && (basis < 0 || axis->intrinsic_minimum);
        if (low == SB_GRID_AUTO && !cyclic) lower = grid_capped_minimum(axis, i, lower, sizes[slot]);
        if (basis >= 0) return lower;
        int64_t upper = (int64_t)c.max * GRID_UNITS;
        if (!cyclic && (low != SB_GRID_FIT || upper > sizes[slot])) upper = sizes[slot];
        return upper > lower ? upper : lower;
    }
    if (basis < 0 && high >= SB_GRID_PERCENT && axis->contributions) {
        int64_t content = (int64_t)axis->contributions[i].max * GRID_UNITS;
        return content > sizes[slot] ? content : sizes[slot];
    }
    if (axis->intrinsic_minimum && (low >= SB_GRID_PERCENT || (!low && high >= SB_GRID_PERCENT))) {
        int64_t content = (int64_t)axis->contributions[i].min * GRID_UNITS;
        if (high >= SB_GRID_PERCENT) return content;
        int64_t cap = grid_length(l, high, basis);
        return content < cap ? content : cap;
    }
    return sizes[slot];
}

static int64_t implicit_content_size(const grid_axis *axis, const grid_room *room, int slot, int i, int basis) {
    const grid_room *r = &room[SB_GRID_COLUMNS + slot];
    bounds c = axis->contributions[i];
    int64_t content = (int64_t)(basis < 0 ? c.max : c.min) * GRID_UNITS;
    if (r->kind == ROOM_FLOOR && (basis >= 0 || content < r->amount)) return r->amount;
    return content;
}

static bool grid_auto_floor(int track, int minimum) {
    return minimum == SB_GRID_AUTO || (!minimum && flexible_track(track));
}

/* Keep the checked integer allocation authoritative if the flexible
 * track shares lose more than one subpixel or move a snapped line. */
static int8_t grid_line_offset(int64_t ticks, int64_t snapped, int64_t allocated, int64_t shares) {
    int64_t units = ticks / (GRID_UNITS / 64);
    if (allocated) {
        int64_t candidate = (ticks - allocated) / (GRID_UNITS / 64) + shares;
        if (candidate >= units - 1 && candidate <= units + 1 && (candidate + 32) / 64 == snapped)
            units = candidate;
    }
    return (int8_t)(units - snapped * 64);
}

/* Percentages use the inner container size before gaps. Only fr tracks
 * divide what remains after gaps and all fixed and percentage tracks. */
static int grid_tracks(sb_layout *l, grid_axis *axis, const int32_t *tracks, const int32_t *minima,
                       int count, int basis, int64_t gap, sb_justify align,
                       const int32_t *pattern, int period, const int *measured) {
    int length = axis->count;
    if (!length) return 0;
    int automatic = 0;
    int64_t sizes[SB_GRID_COLUMNS] = {0};
    grid_room room[2 * SB_GRID_COLUMNS] = {0};
    int64_t implicit[SB_GRID_COLUMNS] = {0};
    int64_t flex_bases = 0;
    bool grow = false;
    int64_t limit = (int64_t)INT_MAX * GRID_UNITS + GRID_UNITS / 2 - 1;
    gap *= GRID_UNITS / 10000;
    if (length > 1 && gap > limit / (length - 1)) return error(l, "grid gap overflow");
    int64_t fixed = gap * (length - 1);
    uint64_t total, prefix = 0;
    for (int i = 0; i < count; ++i) {
        if (tracks[i] == SB_GRID_AUTO) continue;
        bool flex = flexible_track(tracks[i]);
        int64_t minimum;
        if (minima[i] == SB_GRID_FIT || (minima[i] == SB_GRID_AUTO && axis->contributions)) {
            minimum = (int64_t)axis->contributions[axis->leading + i].min * GRID_UNITS;
        } else if (grid_content_track(minima[i])) {
            /* Column contributions include leading implicit tracks. Measured
             * row heights, in contrast, are indexed by explicit track. */
            int content = measured ? measured[i] : axis->contributions[axis->leading + i].min;
            minimum = (int64_t)content * GRID_UNITS;
        } else if (measured && (grid_auto_floor(tracks[i], minima[i]) ||
                   (flex && basis < 0 && minima[i] >= SB_GRID_PERCENT)))
            minimum = (int64_t)measured[i] * GRID_UNITS;
        else if (!measured && axis->auto_floor && grid_auto_floor(tracks[i], minima[i]))
            minimum = (int64_t)axis->contributions[axis->leading + i].min * GRID_UNITS;
        else minimum = grid_length(l, minima[i], basis);
        if (flex) {
            sizes[i] = minimum;
            flex_bases += minimum;
            continue;
        }
        if (grid_content_track(tracks[i])) {
            int content;
            if (measured) content = measured[i];
            else {
                bounds c = axis->contributions[axis->leading + i];
                content = tracks[i] == SB_GRID_MAX_CONTENT ? c.max : c.min;
            }
            sizes[i] = (int64_t)content * GRID_UNITS;
        } else if (basis < 0 && measured && tracks[i] >= SB_GRID_PERCENT) {
            /* A cyclic percentage maximum behaves as auto while measuring
             * intrinsic height. The second pass resolves it against that
             * height, still respecting a larger fixed minimum. */
            sizes[i] = (int64_t)measured[i] * GRID_UNITS;
        } else sizes[i] = grid_length(l, tracks[i], basis);
        if (minima[i] == SB_GRID_FIT) {
            /* fit-content(limit) clamps max-content to the argument, but
             * an item's automatic minimum can still exceed it. */
            int64_t ceiling = (int64_t)axis->contributions[axis->leading + i].max * GRID_UNITS;
            if (sizes[i] > ceiling || (basis < 0 && tracks[i] >= SB_GRID_PERCENT)) sizes[i] = ceiling;
        }
        if (minima[i]) {
            /* Grid §6.6 caps the content-based auto minimum of a unit
             * item at the fixed maximum of its track. */
            if (minima[i] == SB_GRID_AUTO)
                minimum = grid_capped_minimum(axis, axis->leading + i, minimum, sizes[i]);
            if (sizes[i] < minimum) sizes[i] = minimum;
            /* Indefinite rows and max-content columns reach their limits. */
            if (basis >= 0 && sizes[i] > minimum) {
                room[i].amount = sizes[i] - minimum;
                sizes[i] = minimum;
                grow = true;
            }
        }
        fixed += sizes[i];
    }
    if (basis < 0 && measured) {
        uint64_t intrinsic[SB_GRID_COLUMNS] = {0};
        if (intrinsic_flex_rows(l, tracks, count, measured, sizes, intrinsic)) return -1;
        for (int i = 0; i < count; ++i) if (flexible_track(tracks[i])) {
            if (intrinsic[i] > (uint64_t)limit / (GRID_UNITS / 64)) return error(l, "grid row overflow");
            sizes[i] = (int64_t)intrinsic[i] * (GRID_UNITS / 64);
        }
    }
    /* Resolve the repeated pattern once. Each occurrence participates
     * independently in free-space distribution, including leading tracks.
     * An auto slot takes its capacity from the individual item instead. */
    for (int j = 0; j < period; ++j) {
        int low = pattern[SB_GRID_COLUMNS + j], high = pattern[j];
        if (high == SB_GRID_AUTO) { room[SB_GRID_COLUMNS + j].kind = ROOM_CONTENT; continue; }
        if (grid_content_track(high)) {
            grid_room *r = &room[SB_GRID_COLUMNS + j];
            if (low && !grid_content_track(low)) {
                r->kind = ROOM_FLOOR;
                r->amount = grid_length(l, low, basis);
            } else if (low == SB_GRID_MIN_CONTENT && high == SB_GRID_MAX_CONTENT)
                r->kind = ROOM_CONTENT;
            continue;
        }
        int64_t upper = grid_length(l, high, basis);
        if (low == SB_GRID_FIT || grid_content_track(low) || low == SB_GRID_AUTO) {
            implicit[j] = upper;
            room[SB_GRID_COLUMNS + j] = (grid_room){upper, low == SB_GRID_FIT ? ROOM_FIT : ROOM_CAP};
            continue;
        }
        int64_t lower = low ? grid_length(l, low, basis) : upper;
        implicit[j] = lower;
        if (upper > lower) {
            if (basis < 0) implicit[j] = upper;
            else room[SB_GRID_COLUMNS + j].amount = upper - lower;
        }
    }
    for (int i = 0; i < length; ++i) {
        int track = i - axis->leading;
        int value = grid_track_value(track, tracks, count, pattern, period);
        if (value == SB_GRID_AUTO) {
            ++automatic;
            bounds c = axis->contributions[i];
            fixed += (int64_t)(basis < 0 ? c.max : c.min) * GRID_UNITS;
            if (track >= 0 && track < count) room[track].amount = (int64_t)(c.max - c.min) * GRID_UNITS;
            if (c.max > c.min) grow = true;
        } else if (track < 0 || track >= count) {
            int slot = grid_pattern_index(track, count, period);
            fixed += grid_content_track(value) ? implicit_content_size(axis, room, slot, i, basis) :
                     implicit_grid_size(l, axis, pattern, implicit, slot, i, basis);
            if (growth_room(axis, room, count, period, i)) grow = true;
        }
        if (fixed > limit) return error(l, "grid track overflow");
    }
    int64_t remaining = (int64_t)basis * GRID_UNITS - fixed;
    int64_t growth = 0, extra = 0;
    if (grow && remaining > flex_bases) {
        remaining -= flex_bases;
        growth = grid_growth(axis, room, count, period, &remaining, &extra);
        remaining += flex_bases;
    }
    unsigned frozen = grid_flex(tracks, sizes, count, &remaining, &total);
    if (remaining < 0) remaining = 0;
    bool partial = total && total < SB_FLEX_ONE && remaining;
    int scale = partial ? SB_FLEX_ONE : 1;
    int64_t spare = partial ? remaining * (SB_FLEX_ONE - (int)total) : total ? 0 : remaining;
    int64_t cursor = 0, previous = 0, stretched = 0;
    /* Resolve one common fr size in 1/64px units. Carry the leftover
     * fractional part into each successive unfrozen track, including
     * across changes in weight. This keeps adjacent line edges shared. */
    float per_fr = total ? (float)((double)remaining / (GRID_UNITS / 64) * SB_FLEX_ONE / total) : 0;
    float carry = 0;
    int64_t shares = 0;
    int auto_count = 0;
    for (int i = 0; i < length; ++i) {
        int track = i - axis->leading;
        bool explicit_track = track >= 0 && track < count;
        int value = grid_track_value(track, tracks, count, pattern, period);
        int64_t size;
        if (value == SB_GRID_AUTO) {
            bounds c = axis->contributions[i];
            size = (int64_t)(basis < 0 ? c.max : c.min) * GRID_UNITS;
        } else if (explicit_track) size = sizes[track];
        else if (grid_content_track(value))
            size = implicit_content_size(axis, room, grid_pattern_index(track, count, period), i, basis);
        else size = implicit_grid_size(l, axis, pattern, implicit, grid_pattern_index(track, count, period), i, basis);
        if (growth || extra) {
            int64_t capacity = growth_room(axis, room, count, period, i);
            size += growth < capacity ? growth : capacity;
            if (extra && growth < capacity) { ++size; --extra; }
        }
        size *= scale;
        if (value == SB_GRID_AUTO && align == SB_JUSTIFY_STRETCH) {
            uint64_t rest;
            int64_t through = (int64_t)weighted_share(spare, ++auto_count, automatic, &rest);
            size += through - stretched;
            stretched = through;
        }
        int64_t before = previous;
        int64_t prior_shares = shares;
        if (explicit_track && flexible_track(value) && !(frozen & (1u << track))) {
            if (partial) size = remaining * value;
            else {
                uint64_t rest;
                prefix += (unsigned)value;
                int64_t through = (int64_t)weighted_share(remaining, prefix, total, &rest);
                size = through - previous;
                float share = per_fr * ((float)value / SB_FLEX_ONE) + carry;
                int64_t whole = (int64_t)share;
                shares += whole;
                carry = share - whole;
                previous = through;
            }
        }
        int64_t start = cursor + grid_offset(align, spare, length, i);
        int64_t left = (start / scale + GRID_UNITS / 2) / GRID_UNITS;
        int64_t right = ((start + size) / scale + GRID_UNITS / 2) / GRID_UNITS;
        if (right > INT_MAX) return error(l, "grid track overflow");
        axis->spans[i].start = (int)left;
        axis->spans[i].near_offset = grid_line_offset(start / scale, left, before, prior_shares);
        axis->spans[i].far_offset = grid_line_offset((start + size) / scale, right, previous, shares);
        bool intrinsic = basis < 0 && (value >= SB_GRID_PERCENT || (explicit_track && flexible_track(value)));
        axis->spans[i].size = intrinsic ? -1 : (int)(right - left);
        cursor += size;
        if (i + 1 < length) cursor += gap * scale;
    }
    axis->extent = (int)((cursor / scale + GRID_UNITS / 2) / GRID_UNITS);
    return 0;
}

/* A fixed row keeps its specified height even if content overflows it. */
static int finish_grid_row(flow *f, bool defer, int height,
                           flex_item *items, size_t count, int top, int natural_bottom, int *end,
                           grid_row **pending) {
    size_t i;
    if (height >= 0) {
        if (add(f->layout, top, height, end)) return -1;
    } else *end = natural_bottom;
    if (defer) {
        grid_row *row = sb_alloc(&f->layout->arena, sizeof *row + count * sizeof *items);
        if (!row) return -1;
        row->top = top; row->end = *end; row->count = count; row->previous = *pending;
        memcpy(row->items, items, count * sizeof *items);
        *pending = row;
    } else {
        for (i = 0; i < count; ++i)
            if (align_grid_item(f, &items[i], top, *end)) return -1;
    }
    return 0;
}

/* For an auto-height grid use the largest measured contribution per fr.
 * If a size constraint or implicit rows bound the available space, hold
 * rows at their measured minimum when a proportional share is too small.
 * There are at most eight explicit rows. */
static int expand_grid_rows(flow *f, const sb_style *s, grid_row *pending, size_t count,
                            int *bottom, int *offsets) {
    int measured[SB_GRID_COLUMNS] = {0};
    int64_t bases[SB_GRID_COLUMNS] = {0};
    size_t index = count;
    uint64_t numerator, denominator;
    int natural = *bottom - f->y, fixed = natural;
    for (grid_row *row = pending; row; row = row->previous) {
        --index;
        if (index >= s->grid_row_count || !flexible_track(s->grid_rows[index])) continue;
        int size = row->end - row->top;
        measured[index] = size;
        fixed -= size;
        /* An explicit minimum replaces the automatic content floor.
         * The content still contributes to an indefinite grid's size. */
        int minimum = s->grid_row_min[index];
        bool automatic = !minimum || (minimum >= SB_GRID_PERCENT && f->child_height < 0);
        bases[index] = automatic ? (int64_t)size * GRID_UNITS : grid_length(f->layout, minimum, f->child_height);
    }
    /* Resolve the intrinsic height first, then size against that height.
     * Retain 1/64px between passes. Rounding the container to whole pixels
     * too early can change which rows reach their content minimum. */
    uint64_t intrinsic = (uint64_t)fixed * 64, sizes[SB_GRID_COLUMNS] = {0};
    if (intrinsic_flex_rows(f->layout, s->grid_rows, s->grid_row_count, measured, bases, sizes)) return -1;
    for (int i = 0; i < s->grid_row_count; ++i) {
        intrinsic += sizes[i];
        bases[i] /= GRID_UNITS / 64;
    }
    uint64_t rounded = (intrinsic + 32) / 64;
    int height;
    if (resolve_content_height(f, s, rounded > INT_MAX ? INT_MAX : (int)rounded, &height)) return -1;
    if (rounded > INT_MAX && height == INT_MAX) return error(f->layout, "grid row overflow");
    bool bounded = f->child_height >= 0 || (uint64_t)height != rounded;
    /* A cyclic percentage minimum acts as auto during measurement,
     * then resolves against the resulting inner height, even for 0%. */
    int64_t available = bounded ? (int64_t)height * 64 : (int64_t)intrinsic;
    if (f->child_height < 0)
        for (int i = 0; i < s->grid_row_count; ++i)
            if (s->grid_row_min[i] >= SB_GRID_PERCENT)
                bases[i] = available * (s->grid_row_min[i] - SB_GRID_PERCENT) / 10000;
    int64_t remaining = available - (int64_t)fixed * 64;
    unsigned frozen = grid_flex(s->grid_rows, bases, s->grid_row_count, &remaining, &denominator);
    if (denominator < SB_FLEX_ONE) denominator = SB_FLEX_ONE;
    numerator = remaining > 0 ? (uint64_t)remaining : 0;
    uint64_t prefix = 0, pinned = 0;
    int64_t allocated = 0;
    for (int i = 0; i < s->grid_row_count; ++i) {
        offsets[i + 1] = offsets[i];
        if (!flexible_track(s->grid_rows[i])) continue;
        if (frozen & (1u << i)) pinned += bases[i];
        else prefix += s->grid_rows[i];
        uint64_t rest, through = (weighted_share(numerator, prefix, denominator, &rest) + pinned + 32) / 64;
        allocated += measured[i];
        if (through > INT_MAX) return error(f->layout, "grid row overflow");
        offsets[i + 1] = (int)((int64_t)through - allocated);
    }
    if (!bounded) return add(f->layout, f->y, height, bottom);
    return add(f->layout, *bottom, offsets[s->grid_row_count], bottom);
}

static int position_grid_rows(flow *f, const sb_style *style, grid_row *pending,
                              size_t count, int *bottom, grid_axis *rows, bool measured, bool cyclic) {
    int offsets[SB_GRID_COLUMNS + 1] = {0};
    int natural = *bottom - f->y, unplaced = natural;
    if (measured && (expand_grid_rows(f, style, pending, count, bottom, offsets) ||
                     add(f->layout, natural, offsets[style->grid_row_count], &natural))) return -1;
    int height;
    if (resolve_content_height(f, style, *bottom - f->y, &height)) return -1;
    /* Cyclic percentage rows are auto for intrinsic measurement. Resolve
     * them against the resulting height without growing the container. */
    if (cyclic) {
        int bases[SB_GRID_COLUMNS] = {0};
        size_t index = count;
        for (grid_row *row = pending; row; row = row->previous) {
            if (--index < style->grid_row_count) bases[index] = row->end - row->top;
        }
        int64_t gap = gap_exact(f->layout, style->row_gap, style->row_gap_percent, height);
        if (grid_tracks(f->layout, rows, style->grid_rows, style->grid_row_min, style->grid_row_count,
                        height, gap, style->align_content, style->grid_auto_rows,
                        style->grid_auto_row_count, bases)) return -1;
    }
    if (rows) natural = rows->extent;
    int spare = height - natural, late_gap = 0;
    if (!rows && style->row_gap_percent && f->child_height < 0 && count > 1) {
        if (gap_pixels(f->layout, style->row_gap, true, height, &late_gap)) return -1;
        late_gap -= f->row_gap;
        if (late_gap > 0 && count - 1 > (size_t)(INT_MAX - natural) / (unsigned)late_gap)
            return error(f->layout, "grid row gaps too large");
        if (signed_coordinate(f->layout, (int64_t)spare - (int64_t)(count - 1) * late_gap, &spare)) return -1;
    }
    size_t index = count, fixed = style->grid_row_count;
    for (grid_row *row = pending; row; row = row->previous) {
        --index;
        int end = row->end, offset = content_offset(style->align_content, spare, count, index, false);
        if (!rows && index < fixed && add(f->layout, end, offsets[index + 1] - offsets[index], &end))
            return -1;
        /* Only implicit auto tracks take a share of stretch alignment. */
        if (!style->grid_auto_row_count && style->align_content == SB_JUSTIFY_STRETCH &&
            spare > 0 && index >= fixed) {
            offset = flex_proportion(spare, index - fixed, count - fixed);
            int through = flex_proportion(spare, index + 1 - fixed, count - fixed);
            if (add(f->layout, end, through - offset, &end)) return -1;
        }
        int64_t shift = (int64_t)offset + (int64_t)index * late_gap + offsets[index < fixed ? index : fixed];
        /* Column flow measures all rows at the same origin. Walk the
         * natural sizes backwards to find each original row offset. */
        if (style->grid_column_flow && !rows) {
            unplaced -= row->end - row->top;
            shift += unplaced;
            if (index) unplaced -= f->row_gap;
        }
        /* Resolved rows retain fractional gaps even in an overflowing
         * grid. Negative free space may additionally shift the group. */
        if (rows) {
            if (add(f->layout, row->top, rows->spans[index].size, &end)) return -1;
            shift = (int64_t)rows->spans[index].start - (row->top - f->y);
            if (spare < 0 || (!cyclic && f->child_height < 0)) shift += offset;
        }
        for (size_t i = 0; i < row->count; ++i) {
            flex_item *item = &row->items[i];
            /* A measured minmax or percentage row can be smaller than its content.
             * Shrink only the stretchable box, preserving its own minimum,
             * padding and border. Its descendants can still overflow. */
            if ((cyclic || (measured && index < fixed && style->grid_row_min[index])) &&
                item->stretch && item->bottom > end) {
                const sb_style *child = &f->doc->nodes[item->node].style;
                int edge, horizontal, padding[4];
                bounds limits;
                if (box_edges(f->layout, child, item->base, padding, &horizontal, &edge) ||
                    height_bounds(f->layout, child, end - row->top, edge, &limits)) return -1;
                int shrink = item->box.height - edge - limits.min;
                if (shrink > item->bottom - end) shrink = item->bottom - end;
                if (shrink > 0 && stretch_row_item(f->layout, &item->box, -shrink)) return -1;
            }
            if (align_grid_item(f, item, row->top, end) ||
                (shift && translate_commands(f->layout, item->first, item->after, 0, shift))) return -1;
        }
    }
    return 0;
}

/* An inline column flexbox with a definite height contributes one cross
 * size per wrapped line. Limit this path to empty ratio items with fixed
 * main sizes; other content retains the existing intrinsic fallback. */
static int wrapped_column_intrinsic(flow *f, size_t node, int vertical,
                                    int64_t available, int *width) {
    const sb_node *container = &f->doc->nodes[node];
    const sb_style *style = &container->style;
    if (style->display != SB_INLINE_BLOCK || !style->flex_column || !style->flex_wrap ||
        style->flex_reverse || style->wrap_reverse || style->height <= 0 ||
        style->min_height || style->max_height || style->gap_percent || style->row_gap_percent)
        return 0;
    int height, row_gap, column_gap;
    if (resolved_height(f->layout, style, style->height, f->child_height, vertical, &height) ||
        gap_pixels(f->layout, style->row_gap, false, 0, &row_gap) ||
        gap_pixels(f->layout, style->gap, false, 0, &column_gap)) return -1;
    if (style->border_box) height = content_limit(height, vertical);
    flow intrinsic = *f;
    intrinsic.width = 0;
    intrinsic.child_height = height;
    int line_main = 0, line_max = 0, minimum = 0, maximum = 0;
    size_t count = 0, lines = 0;
    bool line_has_item = false;
    for (size_t i = container->first; i; i = f->doc->nodes[i].next) {
        const sb_node *n = &f->doc->nodes[i];
        const sb_style *s = &n->style;
        if (s->display == SB_NONE) continue;
        if (!n->tag) {
            for (const unsigned char *p = (const unsigned char *)n->text; *p; ++p)
                if (!whitespace(*p)) return 0;
            continue;
        }
        if (++count > 256 || s->display != SB_BLOCK || s->position != SB_STATIC ||
            s->float_side || s->clear_side || s->z_index_set || s->order || s->grid ||
            s->flex_row || sb_control_node(n) || !strcmp(n->tag, "img") || n->first ||
            !s->ratio_width || s->width || s->height <= 0 ||
            s->min_height >= SB_WIDTH_CH || s->max_height >= SB_WIDTH_CH ||
            s->margin_percent || s->clip_overflow ||
            s->padding[0] < 0 || s->padding[1] < 0 || s->padding[2] < 0 || s->padding[3] < 0 ||
            s->margin[0] < 0 || s->margin[1] < 0 || s->margin[2] < 0 || s->margin[3] < 0 ||
            s->margin[0] == SB_MARGIN_AUTO || s->margin[1] == SB_MARGIN_AUTO ||
            s->margin[2] == SB_MARGIN_AUTO || s->margin[3] == SB_MARGIN_AUTO ||
            (s->min_width < 0 && s->min_width != INT_MIN) || s->min_width >= SB_WIDTH_CH ||
            (s->max_width < 0 && s->max_width != INT_MIN) || s->max_width >= SB_WIDTH_CH ||
            (s->flex_basis < 0 && s->flex_basis != INT_MIN && s->flex_basis != INT_MIN + 1) ||
            s->flex_basis >= SB_WIDTH_CH) return 0;
        int main = !s->flex_basis ? sb_scaled(f->layout, s->height) :
                   s->flex_basis < 0 ? 0 : sb_scaled(f->layout, s->flex_basis);
        int extra, lo, hi, margins[4], padding[4], horizontal, vertical;
        bounds limits;
        if (box_edges(f->layout, s, 0, padding, &horizontal, &vertical) ||
            box_margins(f->layout, s, 0, margins) ||
            height_bounds(f->layout, s, height, vertical, &limits) ||
            flex_item_sizes(&intrinsic, i, &extra, &lo, NULL, NULL, &hi)) return -1;
        if (!s->min_height) {
            /* In max-content cross sizing the empty item's preferred ratio
             * supplies its automatic main minimum, capped by its specified
             * and maximum heights. Final flex layout is computed separately. */
            int automatic, specified = sb_scaled(f->layout, s->height);
            if (s->border_box) specified = content_limit(specified, vertical);
            if (aspect_transfer(f->layout, s, true, hi, horizontal, vertical, &automatic)) return -1;
            if (automatic > specified) automatic = specified;
            if (automatic > limits.max) automatic = limits.max;
            limits.min = automatic;
        }
        if (s->border_box) main = content_limit(main, vertical);
        main = constrained(main, limits);
        if (add(f->layout, main, vertical, &main)) return -1;
        if (nonnegative_size(f->layout, (int64_t)main + margins[0] + margins[2], &main)) return -1;
        if (nonnegative_size(f->layout, (int64_t)lo + extra, &lo) ||
            nonnegative_size(f->layout, (int64_t)hi + extra, &hi)) return -1;
        if (lo > minimum) minimum = lo;
        if (line_has_item && (int64_t)line_main + row_gap + main > height) {
            if ((lines && add(f->layout, maximum, column_gap, &maximum)) ||
                add(f->layout, maximum, line_max, &maximum)) return -1;
            ++lines;
            line_main = line_max = 0;
            line_has_item = false;
        }
        if ((line_has_item && add(f->layout, line_main, row_gap, &line_main)) ||
            add(f->layout, line_main, main, &line_main)) return -1;
        if (hi > line_max) line_max = hi;
        line_has_item = true;
    }
    if (!line_has_item) return 0;
    if ((lines && add(f->layout, maximum, column_gap, &maximum)) ||
        add(f->layout, maximum, line_max, &maximum)) return -1;
    *width = maximum <= available ? maximum : minimum > available ? minimum : (int)available;
    return 1;
}

/* Intrinsic sizing for simple block children, runs of fixed floats and
 * plain text. Percentage minimums on children contribute zero during
 * measurement and resolve normally in the final layout. */
static int fit_auto_width(flow *f, size_t node, int track, int basis, int *width) {
    const sb_node *item = &f->doc->nodes[node];
    const sb_style *s = &item->style;
    if (s->grid && intrinsic_width(s)) return 0; /* Needs the placement plan in block(). */
    if (zero_intrinsic_content(f->doc, node)) { *width = 0; return 0; }
    int padding[4], edge, vertical, margins[4];
    if (box_edges(f->layout, s, basis, padding, &edge, &vertical) ||
        box_margins(f->layout, s, basis, margins)) return -1;
    int64_t available = s->max_content_width ? INT_MAX : s->min_content_width ? 0 :
                        (int64_t)track - edge - margins[1] - margins[3];
    int wrapped = wrapped_column_intrinsic(f, node, vertical, available, width);
    if (wrapped) return wrapped < 0 ? -1 : 0;
    if (s->display == SB_INLINE_BLOCK && s->flex_row) {
        /* A row contributes the sum of its items and fixed gaps. Wrapping
         * allows the minimum to fall to the widest item. Cyclic percentages
         * use a zero basis for this measurement only. */
        flow intrinsic = *f;
        intrinsic.width = 0;
        int gap, minimum = 0, maximum = 0;
        bool any = false, anonymous = false;
        if (gap_pixels(f->layout, s->gap, s->gap_percent, 0, &gap)) return -1;
        for (size_t i = item->first; i; i = f->doc->nodes[i].next) {
            const sb_node *n = &f->doc->nodes[i];
            if (n->style.display == SB_NONE) continue;
            if (!n->tag) {
                for (const char *t = n->text; *t; ++t)
                    if (!whitespace((unsigned char)*t)) { anonymous = true; break; }
                if (anonymous) break;
                continue;
            }
            int extra, lo, hi;
            if (flex_item_sizes(&intrinsic, i, &extra, &lo, NULL, NULL, &hi)) return -1;
            if (s->flex_column && s->flex_wrap && !s->height && !s->min_height && !s->max_height &&
                n->style.ratio_width && !n->style.width && !n->style.min_width &&
                (!n->style.clip_overflow || n->style.overflow_clip_only) &&
                fixed_block_children(f->doc, n)) {
                int content_minimum, content_maximum, padding[4], horizontal, vertical;
                bounds limits;
                if (block_children_widths(&intrinsic, n, &content_minimum, &content_maximum) ||
                    box_edges(f->layout, &n->style, 0, padding, &horizontal, &vertical) ||
                    width_bounds(f->layout, &n->style, 0, horizontal, &limits)) return -1;
                content_minimum = constrained(content_minimum, limits);
                if (lo < content_minimum) lo = content_minimum;
                if (hi < content_minimum) hi = content_minimum;
            }
            if (nonnegative_size(f->layout, (int64_t)extra + lo, &lo) ||
                nonnegative_size(f->layout, (int64_t)extra + hi, &hi)) return -1;
            if (s->flex_column || s->flex_wrap) {
                if (lo > minimum) minimum = lo;
            } else if (add(f->layout, minimum, any ? gap : 0, &minimum) ||
                       add(f->layout, minimum, lo, &minimum)) return -1;
            if (s->flex_column) {
                if (hi > maximum) maximum = hi;
            } else if (add(f->layout, maximum, any ? gap : 0, &maximum) ||
                       add(f->layout, maximum, hi, &maximum)) return -1;
            any = true;
        }
        if (any && !anonymous) {
            *width = maximum <= available ? maximum : minimum > available ? minimum : (int)available;
            return 0;
        }
    }
    if (simple_intrinsic_text(f->doc, item) ||
        (s->display == SB_INLINE_BLOCK && !s->pre && !s->pre_line)) {
        int minimum, maximum;
        if (intrinsic_text_widths(f, item, &minimum, &maximum)) return -1;
        if (maximum <= available) *width = maximum;
        else *width = minimum > available ? minimum : (int)available;
        return 0;
    }
    const sb_node *child = &f->doc->nodes[item->first];
    if ((child->tag || child->next) && !s->flex_row && !s->grid) {
        int largest = 0, preferred = 0;
        bool floats = false, blocks = false, atomic = false;
        for (size_t i = item->first; i; i = f->doc->nodes[i].next) {
            const sb_node *n = &f->doc->nodes[i];
            const sb_style *cs = &n->style;
            if (cs->display == SB_NONE || cs->position == SB_ABSOLUTE) continue;
            if (!n->tag) {
                for (const char *t = n->text; *t; ++t) if (!whitespace((unsigned char)*t)) return 0;
                continue;
            }
            /* A single fixed inline block contributes its entire outer width.
             * Sibling runs would require distinct min/max line measurements. */
            if (atomic) return 0;
            if (cs->display == SB_INLINE_BLOCK && cs->width && !n->first && !blocks && !floats)
                atomic = true;
            /* An empty ratio child with no definite block size contributes
             * zero, even when the parent has a max-height. */
            bool empty_ratio = cs->ratio_width && !has_height(cs->height, f->child_height) &&
                               !cs->min_height && zero_intrinsic_content(f->doc, i);
            if ((!atomic && cs->display != SB_BLOCK) || cs->flex ||
                cs->padding[1] < 0 || cs->padding[3] < 0 || cs->width < 0 ||
                cs->max_width < 0 || (!cs->width && !empty_ratio &&
                (!cs->min_width || !zero_intrinsic_content(f->doc, i))))
                return 0;
            if (cs->float_side) floats = true;
            else blocks = true;
            if ((floats && blocks) || cs->clear_side) return 0;
            int extra, base, outer;
            flow intrinsic = *f;
            intrinsic.width = 0;
            if (flex_item_sizes(&intrinsic, i, &extra, &base, NULL, NULL, NULL) ||
                nonnegative_size(f->layout, (int64_t)extra + base, &outer)) return -1;
            if (outer > largest) largest = outer;
            if (floats && add(f->layout, preferred, outer, &preferred)) return -1;
        }
        if (!floats || available <= largest) *width = largest;
        else *width = available < preferred ? (int)available : preferred;
        return 0;
    }
    return 0;
}

/* Grow the border, background and clip of an auto-width column item
 * after align-content has assigned the final width of its line. */
static int stretch_column_item(sb_layout *l, const block_geometry *box, int delta) {
    size_t b = box->border_first;
    if (add(l, l->commands[box->clip].w, delta, &l->commands[box->clip].w)) return -1;
    if (box->fill != SIZE_MAX && add(l, l->commands[box->fill].w, delta,
                                     &l->commands[box->fill].w)) return -1;
    if (b != SIZE_MAX &&
        (add(l, l->commands[b].w, delta, &l->commands[b].w) ||
         signed_coordinate(l, (int64_t)l->commands[b + 1].x + delta, &l->commands[b + 1].x) ||
         add(l, l->commands[b + 2].w, delta, &l->commands[b + 2].w))) return -1;
    return 0;
}

/* The vertical main size may depend on wrapped text. Measure blocks at the
 * container origin, then move their command ranges once the line is full.
 * No DOM or paint-order reversal is needed. */
static int place_column(flow *f, const sb_style *style, const flex_line *line,
                        int height, int64_t left, int width) {
    int spare;
    if (line->distributed) spare = line->distributed_spare;
    else {
        if (signed_coordinate(f->layout, height - line->fixed, &spare)) return -1;
        if (flex_lengths(f, line, &spare)) return -1;
    }
    int gap = f->row_gap, cursor = 0;
    uint64_t margins = 0;
    size_t index = 0;
    sb_justify mode = style->justify_content;
    if (mode == SB_JUSTIFY_LEFT || mode == SB_JUSTIFY_RIGHT) mode = SB_JUSTIFY_START;
    mode = flex_distribution(mode, style->flex_reverse);
    for (flex_item *item = line->items; item; item = item->next, ++index) {
        const sb_style *s = &f->doc->nodes[item->node].style;
        int advance, sides[4];
        if (box_margins(f->layout, s, f->width, sides)) return -1;
        if (line->distributed) {
            int content_height, content_width = item->relayout_width;
            int padding[4], horizontal, vertical;
            bounds limits;
            if (add(f->layout, item->base, item->delta, &content_height) ||
                box_edges(f->layout, s, f->width, padding, &horizontal, &vertical) ||
                width_bounds(f->layout, s, f->width, horizontal, &limits)) return -1;
            if (item->align == SB_ITEM_STRETCH) {
                int stretched;
                if (nonnegative_size(f->layout, (int64_t)width - sides[1] - sides[3] - horizontal,
                                     &stretched)) return -1;
                if (!style->flex_wrap || stretched > content_width)
                    content_width = constrained(stretched, limits);
            }
            item->first = f->layout->count;
            if (block(f->layout, f->doc, item->node, f->x, f->width, f->y, &item->bottom,
                      NULL, 0, f->width, f->child_height, block_dimensions(content_width, content_height),
                      &item->box, NULL, f)) return -1;
            item->after = f->layout->count;
            if (finish_item(f, s, item->first)) return -1;
        }
        if (signed_coordinate(f->layout, (int64_t)item->bottom - f->y, &advance)) return -1;
        if (!line->distributed && item->delta && (stretch_row_item(f->layout, &item->box, item->delta) ||
                            signed_coordinate(f->layout, (int64_t)advance + item->delta, &advance))) return -1;
        int offset;
        if (line->auto_margins && spare > 0) {
            if (s->margin[style->flex_reverse ? 2 : 0] == SB_MARGIN_AUTO) ++margins;
            offset = flex_proportion(spare, margins, line->auto_margins);
            if (s->margin[style->flex_reverse ? 0 : 2] == SB_MARGIN_AUTO) ++margins;
        } else offset = content_offset(mode, spare, line->count, index, style->flex_reverse);
        int64_t dy = (int64_t)cursor + offset;
        if (style->flex_reverse) dy = height - dy - advance;

        /* Margins on the cross axis belong to this column, even when the
         * original block was measured against the full container width. */
        int ml = sides[3], mr = sides[1];
        int64_t dx = left + f->x + ml - item->box.x;
        int64_t extra = (int64_t)width - ml - mr - item->box.width;
        if (s->margin[3] == SB_MARGIN_AUTO || s->margin[1] == SB_MARGIN_AUTO) {
            if (extra > 0 && s->margin[3] == SB_MARGIN_AUTO)
                dx += s->margin[1] == SB_MARGIN_AUTO ? extra / 2 : extra;
        } else if (!line->distributed && item->align == SB_ITEM_STRETCH && !s->width && !s->fit_content_width &&
                   !intrinsic_width(s) && !s->max_width && extra > 0) {
            if (extra > INT_MAX) return error(f->layout, "column alignment overflow");
            if (stretch_column_item(f->layout, &item->box, (int)extra)) return -1;
        } else if (item->align == SB_ITEM_CENTER) dx += centered_offset(extra);
        else if (item->align == SB_ITEM_END ||
                 (item->align == SB_ITEM_FLEX_END && !style->wrap_reverse) ||
                 ((item->align == SB_ITEM_FLEX_START || item->align == SB_ITEM_STRETCH) &&
                  style->wrap_reverse)) dx += extra;
        if ((dx || dy) && translate_commands(f->layout, item->first, item->after, dx, dy))
            return -1;
        if (signed_coordinate(f->layout, (int64_t)cursor + advance, &cursor) ||
            (item->next && signed_coordinate(f->layout, (int64_t)cursor + gap, &cursor))) return -1;
    }
    return 0;
}

/* A column item lays out its children before the line is positioned.
 * Resolve the percentage and anticipate a line break here so descendants
 * receive the same snapped content height as the item's background. */
static int column_basis(flow *f, const sb_style *s, int edges, int margins[4], bounds limits,
                        const flex_line *line, int remainder, int *base, int *fraction) {
    const sb_style *container = &f->doc->nodes[f->block].style;
    int basis = s->flex_basis;
    int64_t exact;
    *fraction = 0;
    if (basis == SB_FLEX_CONTENT) { *base = CONTENT_BASIS; return 0; }
    if (basis < 0 && basis != INT_MIN) {
        /* An indefinite percentage, including 0%, resolves to content.
         * A 0px length stays definite even in an auto-height column. */
        if (f->child_height < 0) { *base = CONTENT_BASIS; return 0; }
        exact = basis == INT_MIN + 1 ? 0 : size_exact(f->layout, basis, f->child_height, false);
    } else if (!basis && f->child_height >= 0 && percent_height(s->height)) {
        exact = size_exact(f->layout, s->height, f->child_height, true);
    } else {
        *base = -1;
        if (basis) {
            if (resolved_size(f->layout, basis, f->child_height, base)) return -1;
            if (s->border_box) *base = content_limit(*base, edges);
        }
        return 0;
    }
    if (exact < 0) return error(f->layout, "invalid percentage size");
    if (s->border_box) exact -= (int64_t)edges * 10000;
    if (nonnegative_size(f->layout, (exact + 5000) / 10000, base)) return -1;
    if (exact <= 0 || *base != constrained(*base, limits)) return 0;
    int part = (int)(exact - (int64_t)*base * 10000);
    int64_t outer = (int64_t)*base + edges + margins[0] + margins[2];
    if (container->flex_wrap && exceeds_line(line, f->row_gap, outer, f->child_height, remainder, part))
        remainder = 0;
    int previous = remainder;
    *base = snap_flex_size(*base, part, limits, container->flex_reverse, &remainder);
    *fraction = remainder - previous;
    return 0;
}

/* Measure a column item's hypothetical main and cross sizes. Both the
 * ordinary and deferred-output paths use the same basis and minimum rules. */
static int measure_column_item(flow *f, const sb_node *container, size_t node,
                               const flex_line *line, int remainder, flex_item *item,
                               int *fraction, int *advance, int *outer, bool cyclic_cross) {
    const sb_style *s = &f->doc->nodes[node].style;
    const sb_style *style = &container->style;
    int forced = -1, base, padding[4], horizontal, edge, margins[4];
    bounds limits;
    item->node = node;
    item->align = item_alignment(style, s);
    if (box_edges(f->layout, s, f->width, padding, &horizontal, &edge) ||
        box_margins(f->layout, s, f->width, margins) ||
        height_bounds(f->layout, s, f->child_height, edge, &limits) ||
        column_basis(f, s, edge, margins, limits, line, remainder, &base, fraction)) return -1;
    if (!s->width && (s->fit_content_width || style->flex_wrap || item->align != SB_ITEM_STRETCH ||
                      s->margin[3] == SB_MARGIN_AUTO || s->margin[1] == SB_MARGIN_AUTO)) {
        bool cyclic = cyclic_cross && base == CONTENT_BASIS;
        int track = cyclic ? 0 : f->width;
        /* The parent width is itself intrinsic here; percentage descendants
         * must not use it to make the content basis definite. */
        if (cyclic) forced = 0;
        if (fit_auto_width(f, node, track, f->width, &forced)) return -1;
    }
    item->first = f->layout->count;
    if (block(f->layout, f->doc, node, f->x, f->width, f->y, &item->bottom,
              NULL, 0, f->width, f->child_height, block_dimensions(forced, base), &item->box, NULL, f)) return -1;
    item->after = f->layout->count;
    if (finish_item(f, s, item->first)) return -1;
    int inner = item->box.height - edge;
    if (!s->min_height && (!s->clip_overflow || s->overflow_clip_only)) {
        limits.min = item->box.natural_height;
        const sb_node *n = &f->doc->nodes[node];
        if (s->ratio_width && !s->width && s->height > 0 && (!n->first || cyclic_cross) &&
            strcmp(n->tag, "img") && !sb_control_node(n) &&
            (s->min_width >= 0 || s->min_width == INT_MIN) && s->min_width < SB_WIDTH_CH) {
            bounds cross;
            int transferred;
            /* For border-box ratios, zero cross content still includes its
             * padding and borders when transferred to the main axis. */
            if (width_bounds(f->layout, s, f->width, horizontal, &cross)) return -1;
            if (n->first && !s->min_width) {
                int content_minimum = 0;
                if (fit_auto_width(f, node, 0, f->width, &content_minimum)) return -1;
                content_minimum = constrained(content_minimum, cross);
                if (cross.min < content_minimum) cross.min = content_minimum;
            }
            if (aspect_transfer(f->layout, s, true, cross.min, horizontal, edge, &transferred)) return -1;
            if (limits.min < transferred) limits.min = transferred;
        }
        if (has_height(s->height, f->child_height)) {
            int specified;
            if (resolved_height(f->layout, s, s->height, f->child_height, edge, &specified)) return -1;
            if (s->border_box) specified = content_limit(specified, edge);
            if (limits.min > specified) limits.min = specified;
        }
        if (limits.min > limits.max) limits.min = limits.max;
        if (limits.min > inner) {
            int delta = limits.min - inner;
            if (stretch_row_item(f->layout, &item->box, delta) ||
                signed_coordinate(f->layout, (int64_t)item->bottom + delta, &item->bottom)) return -1;
            inner = limits.min;
        }
    }
    item->base = inner;
    item->raw = item->box.raw_height;
    item->limits = limits;
    /* A content minimum can enlarge the item after measuring it. */
    if (inner != base) *fraction = 0;
    return signed_coordinate(f->layout, (int64_t)item->bottom - f->y, advance) ||
           nonnegative_size(f->layout, (int64_t)item->box.width + margins[1] + margins[3], outer) ? -1 : 0;
}

/* Keep a bounded two-pass path separate from absolute descendants and
 * independent formatting contexts. Those need a separate lifecycle. */
static bool column_ratio_relayout_eligible(const flow *f, const sb_node *container) {
    const sb_style *style = &container->style;
    bool definite = f->child_height >= 0;
    if (style->flex_reverse || style->wrap_reverse ||
        (!definite && (style->display != SB_INLINE_BLOCK || !style->flex_wrap ||
                       style->height || style->min_height || style->max_height)))
        return false;
    size_t root = (size_t)(container - f->doc->nodes), nodes = 0, items = 0, ratios = 0;
    for (size_t i = container->first; i; i = sb_next_node(f->doc, root, i)) {
        const sb_node *n = &f->doc->nodes[i];
        const sb_style *s = &n->style;
        if (++nodes > 4096) return false;
        if (!n->tag) {
            if (n->parent == root || !definite)
                for (const unsigned char *p = (const unsigned char *)n->text; *p; ++p)
                    if (!whitespace(*p)) return false;
            continue;
        }
        if (s->display == SB_NONE) continue;
        if ((s->position != SB_STATIC && s->position != SB_RELATIVE) || s->float_side || s->clear_side ||
            s->grid || s->flex_row || s->display == SB_INLINE_BLOCK || sb_control_node(n) ||
            !strcmp(n->tag, "img")) return false;
        if (!definite && (n->parent != root || n->first) &&
            (s->position != SB_STATIC || s->z_index_set)) return false;
        /* Keep auto-height relayout to static block descendants whose
         * measurements do not depend on text, nested ratios or height percentages. */
        if (!definite && n->parent != root &&
            (s->display != SB_BLOCK || s->ratio_width ||
             (s->height < 0 && s->height != INT_MIN))) return false;
        if (n->parent != root) continue;
        if (!definite && s->height <= 0) return false;
        if (++items > 256 || s->display != SB_BLOCK || s->width ||
            s->fit_content_width || intrinsic_width(s) || s->margin_percent ||
            s->margin[0] == SB_MARGIN_AUTO || s->margin[1] == SB_MARGIN_AUTO ||
            s->margin[2] == SB_MARGIN_AUTO || s->margin[3] == SB_MARGIN_AUTO ||
            (s->min_width < 0 && s->min_width != INT_MIN) || s->min_width >= SB_WIDTH_CH ||
            (s->max_width < 0 && s->max_width != INT_MIN) || s->max_width >= SB_WIDTH_CH)
            return false;
        if (s->ratio_width) ++ratios;
        else if (style->flex_wrap || n->first || s->height || s->flex_basis <= 0 ||
                 s->flex_basis >= SB_WIDTH_CH) return false;
    }
    return items != 0 && ratios != 0;
}

/* Measure in a private command arena, distribute the main sizes, then
 * emit each item once with its final cross size. No measured command,
 * text offset or clip index escapes the private arena. */
static int flex_columns_relayout(flow *f, const sb_node *container) {
    const sb_style *style = &container->style;
    bool definite = f->child_height >= 0;
    sb_layout measured = {.arena.view = f->layout->arena.view, .width = f->layout->width,
                          .zoom = f->layout->zoom, .canvas_source = f->layout->canvas_source};
    flow probe = *f;
    probe.layout = &measured;
    int height, natural = 0, across = 0, remainder = 0;
    flex_line *lines = NULL, *line = NULL;
    flex_item **tail = NULL;
    size_t count = 0;
    if (resolve_content_height(f, style, 0, &height)) goto fail;
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        size_t i = item_node(f, pos);
        const sb_node *n = &f->doc->nodes[i];
        const sb_style *s = &n->style;
        if (!n->tag || s->display == SB_NONE) continue;
        flex_item *item = sb_alloc(&f->layout->arena, sizeof *item);
        if (!item) goto fail;
        int fraction, advance, outer;
        if (measure_column_item(&probe, container, i, line, remainder, item,
                                &fraction, &advance, &outer, !definite)) goto fail;
        if (!line || (style->flex_wrap && definite &&
                      exceeds_line(line, f->row_gap, advance, height, remainder, fraction))) {
            remainder = 0;
            flex_line *next = sb_alloc(&f->layout->arena, sizeof *next);
            if (!next) goto fail;
            if (line) line->next = next; else lines = next;
            line = next;
            tail = &line->items;
            ++count;
        }
        *tail = item; tail = &item->next;
        remainder += fraction;
        line->fixed += (int64_t)advance + (line->count ? f->row_gap : 0);
        if (line->fixed > INT_MAX || line->fixed < INT_MIN) {
            error(f->layout, "flex column too large"); goto fail;
        }
        ++line->count;
    }
    /* An unconstrained auto-height column has a single natural line; its
     * items still resolve percentage heights against an indefinite basis. */
    for (line = lines; line; line = line->next)
        if (line->fixed > natural) natural = (int)line->fixed;
    if (!definite && resolve_content_height(f, style, natural, &height)) goto fail;
    for (line = lines; line; line = line->next) {
        int spare;
        if (signed_coordinate(f->layout, (int64_t)height - line->fixed, &spare) ||
            flex_lengths(f, line, &spare)) goto fail;
        line->distributed = true;
        line->distributed_spare = spare;
        for (flex_item *item = line->items; item; item = item->next) {
            const sb_style *s = &f->doc->nodes[item->node].style;
            int h, width, outer, padding[4], horizontal, vertical, margins[4];
            bounds limits;
            if (add(f->layout, item->base, item->delta, &h) ||
                box_edges(f->layout, s, f->width, padding, &horizontal, &vertical) ||
                box_margins(f->layout, s, f->width, margins) ||
                width_bounds(f->layout, s, f->width, horizontal, &limits)) goto fail;
            if (s->ratio_width) {
                if (aspect_transfer(f->layout, s, false, h, vertical, horizontal, &width)) goto fail;
            } else width = content_limit(item->box.width, horizontal);
            if (!definite && f->doc->nodes[item->node].first && !s->min_width &&
                (!s->clip_overflow || s->overflow_clip_only)) {
                /* The auto cross size must still contain the descendants'
                 * min-content width after the main size is flexed. */
                int content_minimum = 0;
                if (fit_auto_width(f, item->node, 0, f->width, &content_minimum)) goto fail;
                if (width < content_minimum) width = content_minimum;
            }
            item->relayout_width = constrained(width, limits);
            if (nonnegative_size(f->layout, (int64_t)item->relayout_width + horizontal +
                                 margins[1] + margins[3], &outer)) goto fail;
            if (outer > line->cross_size) line->cross_size = outer;
        }
        if (add(f->layout, across, line->cross_size, &across) ||
            (line->next && add(f->layout, across, f->column_gap, &across))) goto fail;
    }
    sb_release(&measured.arena);
    return position_flex_lines(f, style, lines, count, natural, f->column_gap, height, across);
fail:
    sb_release(&measured.arena);
    return -1;
}

static int flex_columns(flow *f, const sb_node *container) {
    const sb_style *style = &container->style;
    if (column_ratio_relayout_eligible(f, container)) return flex_columns_relayout(f, container);
    bool definite = f->child_height >= 0;
    int height, natural = 0, across = 0;
    if (resolve_content_height(f, style, 0, &height)) return -1;
    int limit = height;
    if (!definite && resolve_content_height(f, style, INT_MAX, &limit))
        return -1;
    int gap = f->row_gap, column_gap = f->column_gap, remainder = 0;
    flex_line *lines = NULL, *line = NULL;
    flex_item **tail = NULL;
    size_t count = 0;
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        size_t i = item_node(f, pos);
        const sb_node *n = &f->doc->nodes[i];
        const sb_style *s = &n->style;
        if (!n->tag || s->display == SB_NONE || s->position == SB_ABSOLUTE) continue;
        if (absolute_before(f, i)) return -1;
        flex_item *item = sb_alloc(&f->layout->arena, sizeof *item);
        if (!item) return -1;
        int fraction, advance, outer;
        if (measure_column_item(f, container, i, line, remainder, item,
                                &fraction, &advance, &outer, false)) return -1;
        if (!line || (style->flex_wrap && (definite || has_height(style->max_height, f->height_basis)) &&
                      exceeds_line(line, gap, advance, limit, remainder, fraction))) {
            remainder = 0;
            flex_line *next = sb_alloc(&f->layout->arena, sizeof *next);
            if (!next) return -1;
            if (line) line->next = next;
            else lines = next;
            line = next;
            tail = &line->items;
            ++count;
        }
        *tail = item; tail = &item->next;
        remainder += fraction;
        line->fixed += advance + (line->count ? gap : 0);
        if (line->fixed > INT_MAX || line->fixed < INT_MIN)
            return error(f->layout, "flex column too large");
        line->auto_margins += (s->margin[0] == SB_MARGIN_AUTO) + (s->margin[2] == SB_MARGIN_AUTO);
        ++line->count;
        if (outer > line->cross_size) line->cross_size = outer;
    }
    for (line = lines; line; line = line->next)
        if (line->fixed > natural) natural = (int)line->fixed;
    if (!definite && resolve_content_height(f, style, natural, &height))
        return -1;
    for (line = lines; line; line = line->next)
        if (add(f->layout, across, line->cross_size, &across) ||
            (line->next && add(f->layout, across, column_gap, &across))) return -1;
    return position_flex_lines(f, style, lines, count, natural, column_gap, height, across);
}

static bool simple_percent(int value) {
    return value < 0 && value > -SB_CALC_BASE;
}
/* A percentage item and its percentage limits use the same unsnapped
 * area. Quantize the used size to the same 1/64px unit as the lines
 * before centering, then snap both edges for child layout. */
static int grid_percentage(sb_layout *l, const sb_style *s, grid_span area, bool vertical,
                           sb_item_align align, int edges, int64_t margins, int *forced, int *shift,
                           int8_t *near_edge, int8_t *far_edge) {
    int value = vertical ? s->height : s->width;
    int min = vertical ? s->min_height : s->min_width;
    int max = vertical ? s->max_height : s->max_width;
    int64_t percent = size_exact(l, value, 1, vertical);
    if (percent < 0) return error(l, "invalid grid percentage");
    int64_t basis = (int64_t)area.size * 64 + area.far_offset - area.near_offset;
    int64_t border = (int64_t)edges * 64;
    int64_t inset = s->border_box ? border * 10000 : 0;
    int64_t units = basis * percent - inset;
    if (min || max) {
        bounds limits;
        if (vertical ? height_bounds(l, s, area.size, edges, &limits) :
                       width_bounds(l, s, area.size, edges, &limits)) return -1;
        int64_t cap = simple_percent(max) ? basis * size_exact(l, max, 1, vertical) - inset :
                                           (int64_t)limits.max * 640000;
        int64_t minimum = simple_percent(min) ? basis * size_exact(l, min, 1, vertical) - inset :
                                              (int64_t)limits.min * 640000;
        if (units > cap) units = cap;
        if (units < minimum) units = minimum;
    }
    if (units < 0) units = 0;
    int64_t size = units / 10000;
    int64_t available = basis - border - margins * 64;
    int64_t offset = align == SB_ITEM_CENTER ? (available - size) / 2 :
                     align == SB_ITEM_END || align == SB_ITEM_FLEX_END ? available - size : 0;
    int64_t start = area.near_offset + offset;
    int64_t end = start + size;
    int64_t before = (start + (start >= 0 ? 32 : -31)) / 64;
    int64_t after = (end + (end >= 0 ? 32 : -31)) / 64;
    *near_edge = (int8_t)(start - before * 64);
    *far_edge = (int8_t)(end - after * 64);
    if (signed_coordinate(l, before, shift) || nonnegative_size(l, after - before, forced)) return -1;
    return 0;
}

/* Both placement modes size and align items against the entire grid area. */
static int layout_grid_item(flow *f, const sb_style *style, size_t i, grid_span column,
                            int row_y, grid_span row, int intrinsic, bool measured_row, flex_item *item) {
    int track_height = row.size;
    const sb_node *n = &f->doc->nodes[i];
    sb_layer *before;
    size_t first;
    bool descendant_layer;
    int bottom, forced_height = -1;
    int margins[4];
    if (box_margins(f->layout, &n->style, column.size, margins)) return -1;
    sb_item_align align = item_alignment(style, &n->style);
    /* Grid's normal block-axis alignment preserves preferred ratios. */
    if (align == SB_ITEM_STRETCH && n->style.ratio_width &&
        !(n->style.align_self == SB_ITEM_AUTO ? style->stretch_items : n->style.stretch_self))
        align = SB_ITEM_START;
    bool auto_top = n->style.margin[0] == SB_MARGIN_AUTO, auto_bottom = n->style.margin[2] == SB_MARGIN_AUTO;
    if (track_height >= 0 && !n->style.height && align == SB_ITEM_STRETCH && !auto_top && !auto_bottom) {
        int edge, horizontal, padding[4];
        if (box_edges(f->layout, &n->style, column.size, padding, &horizontal, &edge) ||
            nonnegative_size(f->layout, (int64_t)track_height - edge - margins[0] - margins[2],
                             &forced_height)) return -1;
    }
    sb_item_align justify = n->style.justify_self == SB_ITEM_AUTO
                                ? style->justify_items : n->style.justify_self;
    bool auto_margin = n->style.margin[3] == SB_MARGIN_AUTO || n->style.margin[1] == SB_MARGIN_AUTO;
    int forced_width = -1;
    bool stretch_width = n->style.justify_self == SB_ITEM_AUTO ? style->stretch_columns :
                         n->style.stretch_column_self;
    if (n->style.ratio_width && !n->style.width && !intrinsic_width(&n->style) &&
        !n->style.fit_content_width && !auto_margin && stretch_width) {
        int edge, vertical, padding[4];
        if (box_edges(f->layout, &n->style, column.size, padding, &edge, &vertical) ||
            nonnegative_size(f->layout, (int64_t)column.size - margins[1] - margins[3] - edge,
                             &forced_width)) return -1;
    } else if (!n->style.width && (n->style.fit_content_width || justify != SB_ITEM_STRETCH || auto_margin) &&
               !(n->style.ratio_width && (forced_height >= 0 || has_height(n->style.height, track_height)))) {
        if (intrinsic >= 0) forced_width = intrinsic;
        else if (fit_auto_width(f, i, column.size, column.size, &forced_width)) return -1;
    }
    const sb_style *s = &n->style;
    bool ordinary = !s->ratio_width && !n->pixels;
    bool precise_x = ordinary && !auto_margin && column.size >= 0 && simple_percent(s->width);
    bool precise_y = ordinary && !auto_top && !auto_bottom && track_height >= 0 &&
                     simple_percent(s->height);
    int shift_x = 0, shift_y = 0, horizontal = 0, vertical = 0;
    sb_paint_edges edges = {0};
    /* Fixed boxes move with their aligned edge, while stretched boxes
     * share both track edges. Percentage placement below replaces both. */
    if (ordinary && !auto_margin && justify != SB_ITEM_CENTER)
        edges.left = edges.right = justify == SB_ITEM_END || justify == SB_ITEM_FLEX_END ?
                                   column.far_offset : column.near_offset;
    if (ordinary && !auto_top && !auto_bottom && align != SB_ITEM_CENTER)
        edges.top = edges.bottom = align == SB_ITEM_END || align == SB_ITEM_FLEX_END ?
                                   row.far_offset : row.near_offset;
    if (ordinary && !auto_margin && !s->width && justify == SB_ITEM_STRETCH &&
        !s->min_width && !s->max_width && !intrinsic_width(s) && !s->fit_content_width) {
        edges.left = column.near_offset;
        edges.right = column.far_offset;
    }
    if (ordinary && forced_height >= 0 && !s->min_height && !s->max_height) {
        edges.top = row.near_offset;
        edges.bottom = row.far_offset;
    }
    if (precise_x || precise_y) {
        int padding[4];
        if (box_edges(f->layout, s, column.size, padding, &horizontal, &vertical)) return -1;
        if (precise_x && grid_percentage(f->layout, s, column, false, justify, horizontal,
            (int64_t)margins[1] + margins[3], &forced_width, &shift_x, &edges.left, &edges.right)) return -1;
        if (precise_y && grid_percentage(f->layout, s, row, true, align, vertical,
            (int64_t)margins[0] + margins[2], &forced_height, &shift_y, &edges.top, &edges.bottom)) return -1;
    }
    before = f->layout->layers; first = f->layout->count;
    block_size forced = {forced_width, forced_height, precise_x, precise_y, edges};
    if (block(f->layout, f->doc, i, column.start, column.size, row_y, &bottom,
              NULL, 0, column.size, track_height, forced, &item->box, NULL, f)) return -1;
    if (precise_x) justify = SB_ITEM_START;
    if (precise_y) align = SB_ITEM_START;
    if ((shift_x || shift_y) && translate_commands(f->layout, first, f->layout->count, shift_x, shift_y))
        return -1;
    /* Block sizing already resolves auto margins within this track.
     * Otherwise align the entire margin box, then apply relative offsets. */
    if (!auto_margin && (justify == SB_ITEM_CENTER || justify == SB_ITEM_END ||
                         justify == SB_ITEM_FLEX_END)) {
        int64_t dx = (int64_t)column.start + column.size - item->box.x -
                     item->box.width - margins[1];
        if (justify == SB_ITEM_CENTER) dx = centered_offset(dx);
        if (dx && translate_commands(f->layout, first, f->layout->count, dx, 0)) return -1;
    }
    descendant_layer = before != f->layout->layers;
    if ((n->style.position == SB_RELATIVE || n->style.z_index_set) &&
        record_layer(f, &n->style, first)) return -1;
    item->node = i; item->base = column.size;
    item->bottom = bottom; item->first = first; item->after = f->layout->count;
    item->align = align; item->auto_top = auto_top; item->auto_bottom = auto_bottom;
    /* Measured rows clamp the final stretched size in size_measured_grid_item. */
    item->stretch = align == SB_ITEM_STRETCH && !auto_top && !auto_bottom &&
                       !has_height(n->style.height, track_height) &&
                       (measured_row || !has_height(n->style.max_height, track_height)) && !descendant_layer &&
                       (n->style.position == SB_STATIC || n->style.position == SB_RELATIVE);
    return 0;
}

/* Half-open indices relative to the explicit grid. Negative line
 * numbers count from its far edge, regardless of added implicit tracks.
 * Resolve spans before clamping so a distant line can still reach back
 * into the supported grid (Grid 5.4 and 8.3.1). */
typedef struct { int first, limit; } grid_range;
enum { GRID_TRACK_LIMIT = 10000 };
static bool grid_line_range(int start, int end, unsigned negative, int count, grid_range *range) {
    bool from = start > 0 || (negative & 1);
    bool to = end > 0 || (negative & 2);
    if (!from && !to) return false;
    int64_t a = (int64_t)start + ((negative & 1) ? count + 1 : -1);
    int64_t b = (int64_t)end + ((negative & 2) ? count + 1 : -1);
    if (!from) a = b - (start ? -(int64_t)start : 1);
    else if (!to) b = a + (end ? -(int64_t)end : 1);
    else if (a > b) { int64_t tmp = a; a = b; b = tmp; }
    else if (a == b) ++b;
    range->first = a < -GRID_TRACK_LIMIT ? -GRID_TRACK_LIMIT : a >= GRID_TRACK_LIMIT ? GRID_TRACK_LIMIT - 1 : (int)a;
    range->limit = b > GRID_TRACK_LIMIT ? GRID_TRACK_LIMIT : b <= -GRID_TRACK_LIMIT ? 1 - GRID_TRACK_LIMIT : (int)b;
    return true;
}
static bool grid_ranges(const sb_style *grid, const sb_style *s, grid_range *x, grid_range *y) {
    return grid_line_range(s->grid_column_start, s->grid_column_end, s->grid_negative >> 2, grid->grid_count, x) &&
           grid_line_range(s->grid_row_start, s->grid_row_end, s->grid_negative, grid->grid_row_count, y);
}

/* Grid 8.5, unit cells locked to a row, or to a column in column
 * flow. If the other axis is always automatic, occupied cells form a
 * prefix of each line. A counter per line suffices even in dense mode. */
/* Zero spans denote one track in the standalone unit-placement paths. */
typedef struct { int line, slot, line_span, slot_span; } grid_cell;
static bool grid_auto_unit(int start, int end, unsigned negative) {
    /* An unanchored span of one has the same placement as auto. */
    return !(negative & 3) && (start == 0 || start == -1) && (end == 0 || end == -1);
}

/* Resolve an unanchored span. If both sides specify spans, Grid
 * 8.3.1 discards the end side. Return zero for a definite line. */
static int grid_auto_span(int start, int end, unsigned negative) {
    if ((negative & 3) || start > 0 || end > 0 || start == INT_MIN || end == INT_MIN) return 0;
    return start < 0 ? -start : end < 0 ? -end : 1;
}

/* The track allocator handles both full and partial flexible factors. */
static bool grid_mixed_flex_track(int value) {
    return flexible_track(value);
}

/* The contribution and flex passes handle content, fixed and percentage minima. */
static bool grid_mixed_flex_minimum(int value) {
    return !value || value == SB_GRID_ZERO || grid_content_track(value) ||
           (value < 0 && value > SB_GRID_MAX_CONTENT) || value >= SB_GRID_PERCENT;
}

/* Deferred stretching cannot resize positioned descendant layers. */
static bool grid_relative_simple_subtree(const sb_document *doc, size_t root) {
    for (size_t i = doc->nodes[root].first; i; i = sb_next_node(doc, root, i)) {
        const sb_node *n = &doc->nodes[i];
        if (n->tag && (n->style.position != SB_STATIC || n->style.z_index_set)) return false;
    }
    return true;
}

/* Whole ch sizes resolve to whole measured advances. Fractional ch
 * contributions need subpixel track bases, so retain the fallback. */
static bool grid_mixed_width_safe(int value) {
    if (!value || value == INT_MIN) return true;
    if (value < 0 || value >= SB_WIDTH_CH + 0x10000000) return false;
    return value < SB_WIDTH_CH || (value - SB_WIDTH_CH) % 100 == 0;
}

/* Mixed flex placement measures empty or simple text items. Other
 * horizontal contributions need general intrinsic sizing first. */
static bool grid_mixed_flex_child_safe(flow *f, size_t node) {
    const sb_style *s = &f->doc->nodes[node].style;
    bool safe_position = s->position == SB_STATIC || s->position == SB_RELATIVE;
    if ((s->position == SB_RELATIVE && !has_height(s->height, -1) &&
         !grid_relative_simple_subtree(f->doc, node)) ||
        s->grid || s->flex_row || s->fit_content_width ||
        s->min_content_width || s->max_content_width ||
        !grid_mixed_width_safe(s->width) || (s->width && !safe_position) ||
        !grid_mixed_width_safe(s->min_width) ||
        (s->max_width < 0 && s->max_width != INT_MIN) || s->max_width >= SB_WIDTH_CH ||
        s->padding[0] < 0 || s->padding[1] < 0 || s->padding[2] < 0 || s->padding[3] < 0 ||
        ((s->border || s->padding[1] || s->padding[3] || s->margin[1] || s->margin[3]) &&
         !safe_position) || (s->margin_percent & 10u)) return false;
    return zero_intrinsic_content(f->doc, node) || simple_intrinsic_text(f->doc, &f->doc->nodes[node]);
}

/* Text spanning flexible columns needs distribution that this path does
 * not yet perform; explicit positive minima contribute even when empty. */
static bool grid_spanning_flex_floor(const sb_document *doc, size_t node, bool content_minimum) {
    const sb_style *s = &doc->nodes[node].style;
    if (s->width || s->border || s->padding[1] || s->padding[3] || s->margin[1] || s->margin[3] ||
        (s->min_width && s->min_width != INT_MIN)) return true;
    return !zero_intrinsic_content(doc, node) &&
           (content_minimum || (s->min_width != INT_MIN && (!s->clip_overflow || s->overflow_clip_only)));
}

enum { GRID_MIXED_MINOR = 8, GRID_MIXED_MAJOR = 256 };

static bool grid_mixed_area_free(const unsigned char *occupied, int line, int span, unsigned mask) {
    for (int i = 0; i < span; ++i) if (occupied[line + i] & mask) return false;
    return true;
}

/* Place in major/minor coordinates; row flow and column flow transpose
 * the same bounded occupancy matrix. Extents are published only on success. */
static int grid_mixed_place(const sb_style *grid, grid_cell *cells, size_t count,
                            int *minor_limit, int *major_limit) {
    int minor = *minor_limit, major = *major_limit;
    unsigned char occupied[GRID_MIXED_MAJOR] = {0}, next[GRID_MIXED_MAJOR] = {0};
    for (size_t i = 0; i < count; ++i)
        if (cells[i].line != INT_MIN && cells[i].slot != INT_MIN) {
            int major_span = cells[i].line_span ? cells[i].line_span : 1;
            int minor_span = cells[i].slot_span ? cells[i].slot_span : 1;
            unsigned char mask = (unsigned char)(((1u << minor_span) - 1u) << cells[i].slot);
            for (int line = cells[i].line; line < cells[i].line + major_span; ++line) occupied[line] |= mask;
        }
    /* Major-axis-locked items precede the automatic cursor in
     * order-modified document order. Add implicit minor tracks as required. */
    for (size_t i = 0; i < count; ++i) {
        if (cells[i].line == INT_MIN || cells[i].slot != INT_MIN) continue;
        int row = cells[i].line, col = grid->grid_dense ? 0 : next[row];
        int span = cells[i].slot_span ? cells[i].slot_span : 1;
        int line_span = cells[i].line_span ? cells[i].line_span : 1;
        while (col + span <= GRID_MIXED_MINOR) {
            unsigned mask = ((1u << span) - 1u) << col;
            if (grid_mixed_area_free(occupied, row, line_span, mask)) break;
            ++col;
        }
        if (col + span > GRID_MIXED_MINOR) return 0;
        if (col + span > minor) minor = col + span;
        cells[i].slot = col;
        unsigned char mask = (unsigned char)(((1u << span) - 1u) << col);
        for (int j = 0; j < line_span; ++j) occupied[row + j] |= mask;
        /* Sparse step 2 remembers items placed with this start line; a
         * later item starting on another covered line starts its own cursor. */
        next[row] = (unsigned char)(col + span);
    }
    int row = 0, col = 0;
    for (size_t i = 0; i < count; ++i) {
        if (cells[i].line != INT_MIN) continue;
        int locked = cells[i].slot;
        int span = cells[i].slot_span ? cells[i].slot_span : 1;
        int line_span = cells[i].line_span ? cells[i].line_span : 1;
        if (grid->grid_dense) row = col = 0;
        if (locked != INT_MIN) {
            if (!grid->grid_dense && locked < col) ++row;
            col = locked;
            unsigned mask = ((1u << span) - 1u) << col;
            while (row <= GRID_MIXED_MAJOR - line_span &&
                   !grid_mixed_area_free(occupied, row, line_span, mask)) ++row;
        } else {
            while (row <= GRID_MIXED_MAJOR - line_span) {
                if (col + span > minor) { col = 0; ++row; continue; }
                unsigned mask = ((1u << span) - 1u) << col;
                if (grid_mixed_area_free(occupied, row, line_span, mask)) break;
                if (++col == minor) { col = 0; ++row; }
            }
        }
        if (row > GRID_MIXED_MAJOR - line_span) return 0;
        cells[i] = (grid_cell){.line = row, .slot = col, .line_span = line_span, .slot_span = span};
        unsigned char mask = (unsigned char)(((1u << span) - 1u) << col);
        for (int i = 0; i < line_span; ++i) occupied[row + i] |= mask;
        if (row + line_span > major) major = row + line_span;
        col += span;
        if (col == minor) { col = 0; ++row; }
    }
    *minor_limit = minor;
    *major_limit = major;
    return 1;
}

/* Normalize leading implicit tracks for the bounded matrix, then restore
 * coordinates relative to the explicit grid after placement. */
static int grid_mixed_place_ranges(const sb_style *grid, grid_cell *cells, size_t count,
                                   grid_range *minor, grid_range *major) {
    int minor_length = minor->limit - minor->first, major_length = major->limit - major->first;
    if (minor_length <= 0 || minor_length > GRID_MIXED_MINOR || major_length < 0 ||
        major_length > GRID_MIXED_MAJOR) return 0;
    for (size_t i = 0; i < count; ++i) {
        if (cells[i].slot != INT_MIN) cells[i].slot -= minor->first;
        if (cells[i].line != INT_MIN) cells[i].line -= major->first;
    }
    if (!grid_mixed_place(grid, cells, count, &minor_length, &major_length)) return 0;
    for (size_t i = 0; i < count; ++i) {
        cells[i].slot += minor->first;
        cells[i].line += major->first;
    }
    minor->limit = minor->first + minor_length;
    major->limit = major->first + major_length;
    return 1;
}

/* Partially automatic major spans are limited to integer fixed tracks. */
static bool grid_mixed_fixed_tracks(const sb_style *grid, bool rows, int first, int limit) {
    const int32_t *tracks = rows ? grid->grid_rows : grid->grid_columns;
    const int32_t *pattern = rows ? grid->grid_auto_rows : grid->grid_auto_columns;
    int explicit_count = rows ? grid->grid_row_count : grid->grid_count;
    int period = rows ? grid->grid_auto_row_count : grid->grid_auto_column_count;
    for (int i = first; i < limit; ++i) {
        int value = grid_track_value(i, tracks, explicit_count, pattern, period);
        bool plain = !grid_track_minimum(grid, rows, i);
        if (!plain || (value != SB_GRID_ZERO && !(value < 0 && value > SB_GRID_FRACTION))) return false;
    }
    return true;
}

/* The content-row pass measures up to eight auto/fixed rows with absolute gutters. */
static bool grid_mixed_content_rows(const sb_style *grid, int first, int limit) {
    if (grid->row_gap_percent || limit - first > SB_GRID_COLUMNS) return false;
    bool any_auto = false;
    for (int i = first; i < limit; ++i) {
        int value = grid_track_value(i, grid->grid_rows, grid->grid_row_count,
                                     grid->grid_auto_rows, grid->grid_auto_row_count);
        if (value == SB_GRID_AUTO) { any_auto = true; continue; }
        bool plain = !grid_track_minimum(grid, true, i);
        if (!plain || (value != SB_GRID_ZERO && !(value < 0 && value > SB_GRID_FRACTION))) return false;
    }
    return any_auto;
}

/* The column contribution pass has the same bounded auto/fixed support. */
static bool grid_mixed_content_columns(const sb_style *grid, int first, int limit) {
    if (grid->gap_percent || limit - first > SB_GRID_COLUMNS) return false;
    bool any_auto = false;
    for (int i = first; i < limit; ++i) {
        int value = grid_track_value(i, grid->grid_columns, grid->grid_count,
                                     grid->grid_auto_columns, grid->grid_auto_column_count);
        if (value == SB_GRID_AUTO) { any_auto = true; continue; }
        bool plain = !grid_track_minimum(grid, false, i);
        if (!plain || (value != SB_GRID_ZERO && !(value < 0 && value > SB_GRID_FRACTION))) return false;
    }
    return any_auto;
}

/* Grid 8.5, steps 1, 2 and 4. For row flow, reserve definite cells,
 * place row-locked items, then scan auto-row items. Explicit cells may
 * overlap; automatic placement skips occupied cells. Keep the matrix
 * bounded and leave other placement to existing paths. */
static int grid_mixed_cells(flow *f, const sb_node *container, size_t count,
                            grid_range *columns, grid_range *rows, grid_cell **out) {
    enum { MIXED_COLUMNS = 8, MIXED_ROWS = 256 };
    const sb_style *grid = &container->style;
    if (grid->grid_column_flow || !grid->grid_count ||
        columns->limit - columns->first > MIXED_COLUMNS || rows->limit - rows->first > MIXED_ROWS ||
        count > MIXED_COLUMNS * MIXED_ROWS || count > SIZE_MAX / sizeof(grid_cell)) return 0;
    grid_cell *cells = sb_alloc(&f->layout->arena, count * sizeof(*cells));
    if (!cells) return -1;
    grid_range x_extent = *columns, y_extent = *rows;
    bool has_auto = false, has_fixed = false, has_row = false, has_column = false, has_auto_span = false;
    bool flex_safe = !grid->fit_content_width && !grid->min_content_width && !grid->max_content_width;
    bool flex_span = false, spanning_text_floor = false, has_partial_major_span = false;
    bool content_minimum = false;
    for (int i = 0; i < grid->grid_count; ++i)
        if (grid_mixed_flex_track(grid->grid_columns[i]) &&
            grid_content_track(grid->grid_column_min[i])) content_minimum = true;
    int largest_auto_span = 1;
    size_t ordinal = 0;
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        size_t node = item_node(f, pos);
        const sb_node *n = &f->doc->nodes[node];
        const sb_style *s = &n->style;
        if (!n->tag || s->display == SB_NONE || s->position == SB_ABSOLUTE) continue;
        if (!grid_mixed_flex_child_safe(f, node)) flex_safe = false;
        grid_cell *cell = &cells[ordinal++];
        int span = grid_auto_span(s->grid_column_start, s->grid_column_end, s->grid_negative >> 2);
        int line_span = grid_auto_span(s->grid_row_start, s->grid_row_end, s->grid_negative);
        if (span && line_span) {
            if (span > MIXED_COLUMNS || line_span > MIXED_ROWS) return 0;
            *cell = (grid_cell){.line = INT_MIN, .slot = INT_MIN, .line_span = line_span, .slot_span = span};
            has_auto = true;
            if (line_span > 1) has_partial_major_span = true;
            if (span > 1) {
                has_auto_span = true;
                if (grid_spanning_flex_floor(f->doc, node, content_minimum))
                    spanning_text_floor = true;
            }
            if (span > largest_auto_span) largest_auto_span = span;
            continue;
        }
        grid_range x, y;
        if (line_span) {
            if (line_span > MIXED_ROWS ||
                !grid_line_range(s->grid_column_start, s->grid_column_end, s->grid_negative >> 2,
                                 grid->grid_count, &x)) return 0;
            int width = x.limit - x.first;
            *cell = (grid_cell){.line = INT_MIN, .slot = x.first, .line_span = line_span, .slot_span = width};
            has_auto = has_column = true;
            if (line_span > 1) has_partial_major_span = true;
            if (width > 1) {
                has_auto_span = true;
                if (grid_spanning_flex_floor(f->doc, node, content_minimum))
                    spanning_text_floor = true;
            }
            if (x.first < x_extent.first) x_extent.first = x.first;
            if (x.limit > x_extent.limit) x_extent.limit = x.limit;
            continue;
        }
        if (span) {
            if (span > MIXED_COLUMNS ||
                !grid_line_range(s->grid_row_start, s->grid_row_end, s->grid_negative,
                                 grid->grid_row_count, &y)) return 0;
            int major_span = y.limit - y.first;
            *cell = (grid_cell){.line = y.first, .slot = INT_MIN, .line_span = major_span, .slot_span = span};
            has_row = true;
            if (major_span > 1) has_partial_major_span = true;
            if (span > 1) {
                has_auto_span = true;
                if (grid_spanning_flex_floor(f->doc, node, content_minimum))
                    spanning_text_floor = true;
            }
            if (y.first < y_extent.first) y_extent.first = y.first;
            if (y.limit > y_extent.limit) y_extent.limit = y.limit;
            continue;
        }
        if (!grid_ranges(grid, s, &x, &y) || x.limit - x.first > MIXED_COLUMNS ||
            y.limit - y.first > MIXED_ROWS) return 0;
        /* Mixed spanning placement admits fixed integer tracks and the
         * bounded flex case checked against item minimums below. */
        if (x.limit > x.first + 1) for (int j = x.first; j < x.limit; ++j) {
            int value = grid_track_value(j, grid->grid_columns, grid->grid_count,
                                         grid->grid_auto_columns, grid->grid_auto_column_count);
            bool plain = !grid_track_minimum(grid, false, j);
            bool flex = j >= 0 && j < grid->grid_count && grid_mixed_flex_track(value) &&
                        grid_mixed_flex_minimum(grid->grid_column_min[j]);
            if (flex) flex_span = true;
            if (!flex && (!plain || (value != SB_GRID_ZERO && !(value < 0 && value > SB_GRID_FRACTION))))
                return 0;
        }
        *cell = (grid_cell){.line = y.first, .slot = x.first,
                            .line_span = y.limit - y.first, .slot_span = x.limit - x.first};
        if (x.limit > x.first + 1 && grid_spanning_flex_floor(f->doc, node, content_minimum))
            spanning_text_floor = true;
        has_fixed = true;
        if (x.first < x_extent.first) x_extent.first = x.first;
        if (x.limit > x_extent.limit) x_extent.limit = x.limit;
        if (y.first < y_extent.first) y_extent.first = y.first;
        if (y.limit > y_extent.limit) y_extent.limit = y.limit;
    }
    if (largest_auto_span > x_extent.limit - x_extent.first)
        x_extent.limit = x_extent.first + largest_auto_span;
    if ((!has_auto && !has_row) || (!has_fixed && !(has_row && has_column) && !has_auto_span && !has_partial_major_span) ||
        x_extent.limit <= x_extent.first) return 0;
    if (!grid_mixed_place_ranges(grid, cells, count, &x_extent, &y_extent)) return 0;
    if (has_partial_major_span) {
        if (!grid_mixed_fixed_tracks(grid, true, y_extent.first, y_extent.limit) &&
            !grid_mixed_content_rows(grid, y_extent.first, y_extent.limit)) return 0;
        if (!grid_mixed_fixed_tracks(grid, false, x_extent.first, x_extent.limit)) {
            if (!grid_mixed_content_rows(grid, y_extent.first, y_extent.limit) ||
                !flex_safe) return 0;
            for (int i = x_extent.first; i < x_extent.limit; ++i) {
                int value = grid_track_value(i, grid->grid_columns, grid->grid_count,
                                             grid->grid_auto_columns, grid->grid_auto_column_count);
                bool plain = !grid_track_minimum(grid, false, i);
                bool flex = i >= 0 && i < grid->grid_count && grid_mixed_flex_track(value) &&
                            grid_mixed_flex_minimum(grid->grid_column_min[i]);
                if (flex) flex_span = true;
                else if (!plain || (value != SB_GRID_ZERO && !(value < 0 && value > SB_GRID_FRACTION)))
                    return 0;
            }
        }
    }
    /* A spanning item's content floor across flexible tracks is not yet measured. */
    if (has_auto_span || flex_span) for (int i = x_extent.first; i < x_extent.limit; ++i) {
        int value = grid_track_value(i, grid->grid_columns, grid->grid_count,
                                     grid->grid_auto_columns, grid->grid_auto_column_count);
        bool plain = !grid_track_minimum(grid, false, i);
        bool flex = i >= 0 && i < grid->grid_count && grid_mixed_flex_track(value) &&
                            grid_mixed_flex_minimum(grid->grid_column_min[i]);
        if (flex) flex_span = true;
        if (!flex && (!plain || (value != SB_GRID_ZERO && !(value < 0 && value > SB_GRID_FRACTION))))
            return 0;
    }
    if (flex_span && (!flex_safe || spanning_text_floor)) return 0;
    *columns = x_extent;
    *rows = y_extent;
    *out = cells;
    return 1;
}

/* Transpose the bounded mixed-placement path for column flow. Participating
 * rows, and columns crossed by a span, use fixed integer tracks. */
static int grid_mixed_column_cells(flow *f, const sb_node *container, size_t count,
                                   grid_range *columns, grid_range *rows, grid_cell **out) {
    const sb_style *grid = &container->style;
    if (!grid->grid_column_flow || !grid->grid_row_count ||
        columns->limit - columns->first > GRID_MIXED_MAJOR || rows->limit - rows->first > GRID_MIXED_MINOR ||
        count > GRID_MIXED_MINOR * GRID_MIXED_MAJOR || count > SIZE_MAX / sizeof(grid_cell)) return 0;
    grid_cell *cells = sb_alloc(&f->layout->arena, count * sizeof(*cells));
    if (!cells) return -1;
    grid_range x_extent = *columns, y_extent = *rows;
    bool has_auto = false, has_fixed = false, has_major = false, has_minor = false, has_span = false;
    bool has_partial_major_span = false, has_content_column_span = false;
    int largest_auto_span = 1;
    size_t ordinal = 0;
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        const sb_node *n = &f->doc->nodes[item_node(f, pos)];
        const sb_style *s = &n->style;
        if (!n->tag || s->display == SB_NONE || s->position == SB_ABSOLUTE) continue;
        grid_cell *cell = &cells[ordinal++];
        int span = grid_auto_span(s->grid_row_start, s->grid_row_end, s->grid_negative);
        int line_span = grid_auto_span(s->grid_column_start, s->grid_column_end, s->grid_negative >> 2);
        if (span && line_span) {
            if (span > GRID_MIXED_MINOR || line_span > GRID_MIXED_MAJOR) return 0;
            *cell = (grid_cell){.line = INT_MIN, .slot = INT_MIN, .line_span = line_span, .slot_span = span};
            has_auto = true;
            if (line_span > 1) has_partial_major_span = has_span = true;
            if (span > 1) has_span = true;
            if (span > largest_auto_span) largest_auto_span = span;
            continue;
        }
        grid_range x, y;
        if (line_span) {
            if (line_span > GRID_MIXED_MAJOR ||
                !grid_line_range(s->grid_row_start, s->grid_row_end, s->grid_negative,
                                 grid->grid_row_count, &y)) return 0;
            int height = y.limit - y.first;
            *cell = (grid_cell){.line = INT_MIN, .slot = y.first, .line_span = line_span, .slot_span = height};
            has_auto = has_minor = true;
            if (line_span > 1) has_partial_major_span = has_span = true;
            if (height > 1) has_span = true;
            if (y.first < y_extent.first) y_extent.first = y.first;
            if (y.limit > y_extent.limit) y_extent.limit = y.limit;
            continue;
        }
        if (span) {
            if (span > GRID_MIXED_MINOR ||
                !grid_line_range(s->grid_column_start, s->grid_column_end, s->grid_negative >> 2,
                                 grid->grid_count, &x)) return 0;
            int major_span = x.limit - x.first;
            *cell = (grid_cell){.line = x.first, .slot = INT_MIN, .line_span = major_span, .slot_span = span};
            has_major = true;
            if (major_span > 1) has_partial_major_span = has_span = true;
            if (span > 1) has_span = true;
            if (x.first < x_extent.first) x_extent.first = x.first;
            if (x.limit > x_extent.limit) x_extent.limit = x.limit;
            continue;
        }
        if (!grid_ranges(grid, s, &x, &y) || x.limit - x.first > GRID_MIXED_MAJOR ||
            y.limit - y.first > GRID_MIXED_MINOR) return 0;
        if (x.limit > x.first + 1 && !grid_mixed_fixed_tracks(grid, false, x.first, x.limit)) {
            if (!grid_mixed_content_columns(grid, x.first, x.limit)) return 0;
            has_content_column_span = true;
        }
        *cell = (grid_cell){.line = x.first, .slot = y.first,
                            .line_span = x.limit - x.first, .slot_span = y.limit - y.first};
        has_fixed = true;
        if (x.limit > x.first + 1 || y.limit > y.first + 1) has_span = true;
        if (x.first < x_extent.first) x_extent.first = x.first;
        if (x.limit > x_extent.limit) x_extent.limit = x.limit;
        if (y.first < y_extent.first) y_extent.first = y.first;
        if (y.limit > y_extent.limit) y_extent.limit = y.limit;
    }
    if (largest_auto_span > y_extent.limit - y_extent.first)
        y_extent.limit = y_extent.first + largest_auto_span;
    /* Keep standalone unit-only major-locked or minor-locked families on
     * their existing paths; use the matrix when both kinds interact. */
    if ((!has_auto && !has_major) ||
        (!has_fixed && !(has_major && has_minor) && !has_span) || y_extent.limit <= y_extent.first) return 0;
    if (!grid_mixed_place_ranges(grid, cells, count, &y_extent, &x_extent)) return 0;
    if (has_content_column_span && x_extent.limit - x_extent.first > SB_GRID_COLUMNS) return 0;
    if (has_partial_major_span &&
        !grid_mixed_fixed_tracks(grid, false, x_extent.first, x_extent.limit) &&
        !grid_mixed_content_columns(grid, x_extent.first, x_extent.limit)) return 0;
    for (int i = y_extent.first; i < y_extent.limit; ++i) {
        int value = grid_track_value(i, grid->grid_rows, grid->grid_row_count,
                                     grid->grid_auto_rows, grid->grid_auto_row_count);
        bool plain = !grid_track_minimum(grid, true, i);
        /* Implicit ranges and content tracks resolve after unit placement. */
        if (!has_span && (i < 0 || i >= grid->grid_row_count) &&
            (grid_content_track(value) || !plain)) continue;
        /* Leading unit placement can use the content-row measurement pass. */
        if (value == SB_GRID_AUTO && !has_span && (x_extent.first < 0 || y_extent.first < 0)) continue;
        if (!plain || (value != SB_GRID_ZERO && !(value < 0 && value > SB_GRID_FRACTION))) return 0;
    }
    *columns = x_extent;
    *rows = y_extent;
    *out = cells;
    return 1;
}

/* Grid 8.5, step 4. All lines are automatic, but a unit item may
 * specify its slot (a column in row flow). Find both implicit edges
 * before placing anything. Sparse placement only moves forward. In
 * dense mode each slot fills from the first line down, so its next
 * free line and one cursor for automatic items suffice. */
static int grid_slot_cells(flow *f, const sb_node *container, size_t count,
                           grid_range *major, grid_range *minor, grid_cell **out) {
    bool transpose = container->style.grid_column_flow;
    int tracks = transpose ? container->style.grid_row_count : container->style.grid_count;
    if (count > SIZE_MAX / sizeof(grid_cell)) return 0;
    grid_cell *cells = sb_alloc(&f->layout->arena, count * sizeof(*cells));
    if (!cells) return -1;
    size_t ordinal = 0;
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        const sb_node *n = &f->doc->nodes[item_node(f, pos)];
        const sb_style *s = &n->style;
        if (!n->tag || s->display == SB_NONE || s->position == SB_ABSOLUTE) continue;
        if (!grid_auto_unit(transpose ? s->grid_column_start : s->grid_row_start,
                            transpose ? s->grid_column_end : s->grid_row_end,
                            s->grid_negative >> (transpose ? 2 : 0))) return 0;
        int start = transpose ? s->grid_row_start : s->grid_column_start;
        int end = transpose ? s->grid_row_end : s->grid_column_end;
        unsigned negative = s->grid_negative >> (transpose ? 0 : 2);
        grid_cell *cell = &cells[ordinal++];
        *cell = (grid_cell){0};
        if (grid_auto_unit(start, end, negative)) {
            cell->slot = INT_MIN;
            continue;
        }
        grid_range slot;
        if (!grid_line_range(start, end, negative, tracks, &slot) ||
            slot.limit != slot.first + 1) return 0;
        cell->slot = slot.first;
        if (slot.first < minor->first) minor->first = slot.first;
        if (slot.limit > minor->limit) minor->limit = slot.limit;
    }
    int length = minor->limit - minor->first;
    if (!length) return 0;
    int *next = NULL;
    if (container->style.grid_dense) {
        next = sb_alloc(&f->layout->arena, (size_t)length * sizeof(*next));
        if (!next) return -1;
    }
    int line = 0, slot = minor->first;
    for (size_t i = 0; i < count; ++i) {
        int locked = cells[i].slot;
        if (next && locked != INT_MIN) {
            cells[i].line = next[locked - minor->first]++;
        } else {
            if (locked != INT_MIN) {
                if (locked < slot) ++line;
                slot = locked;
            }
            for (;;) {
                if (slot == minor->limit) { slot = minor->first; ++line; }
                if (!next || next[slot - minor->first] <= line) break;
                ++slot;
            }
            if (next) ++next[slot - minor->first];
            cells[i] = (grid_cell){.line = line, .slot = slot++};
        }
        if (cells[i].line >= GRID_TRACK_LIMIT) cells[i].line = GRID_TRACK_LIMIT - 1;
        if (cells[i].line >= major->limit) major->limit = cells[i].line + 1;
    }
    *out = cells;
    return 1;
}

static int grid_locked_cells(flow *f, const sb_node *container, size_t count,
                             grid_range *columns, grid_range *rows, grid_cell **out) {
    const sb_style *grid = &container->style;
    bool transpose = grid->grid_column_flow;
    grid_range *major = transpose ? columns : rows, *minor = transpose ? rows : columns;
    int tracks = transpose ? grid->grid_count : grid->grid_row_count;
    for (size_t i = container->first; i; i = f->doc->nodes[i].next) {
        const sb_node *n = &f->doc->nodes[i];
        const sb_style *s = &n->style;
        if (!n->tag || s->display == SB_NONE || s->position == SB_ABSOLUTE) continue;
        if (!grid_auto_unit(transpose ? s->grid_row_start : s->grid_column_start,
                            transpose ? s->grid_row_end : s->grid_column_end,
                            s->grid_negative >> (transpose ? 0 : 2)))
            return grid_slot_cells(f, container, count, major, minor, out);
        int start = transpose ? s->grid_column_start : s->grid_row_start;
        int end = transpose ? s->grid_column_end : s->grid_row_end;
        unsigned negative = s->grid_negative >> (transpose ? 2 : 0);
        if (grid_auto_unit(start, end, negative)) continue;
        grid_range line;
        if (!grid_line_range(start, end, negative, tracks, &line) ||
            line.limit != line.first + 1) return 0;
        if (line.first < major->first) major->first = line.first;
        if (line.limit > major->limit) major->limit = line.limit;
    }
    int length = major->limit - major->first;
    if (!length || count > SIZE_MAX / sizeof(grid_cell)) return 0;
    int *used = sb_alloc(&f->layout->arena, (size_t)length * sizeof(*used));
    grid_cell *cells = sb_alloc(&f->layout->arena, count * sizeof(*cells));
    if (!used || !cells) return -1;
    size_t ordinal = 0;
    /* Assign every locked item before advancing the automatic cursor.
     * Keep the resulting array in paint order for both sizing passes. */
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        const sb_node *n = &f->doc->nodes[item_node(f, pos)];
        const sb_style *s = &n->style;
        if (!n->tag || s->display == SB_NONE || s->position == SB_ABSOLUTE) continue;
        grid_cell *cell = &cells[ordinal++];
        *cell = (grid_cell){0};
        grid_range line;
        if (!grid_line_range(transpose ? s->grid_column_start : s->grid_row_start,
                             transpose ? s->grid_column_end : s->grid_row_end,
                             s->grid_negative >> (transpose ? 2 : 0), tracks, &line)) {
            cell->line = INT_MIN;
            continue;
        }
        cell->line = line.first;
        int *next = &used[line.first - major->first];
        if (*next < GRID_TRACK_LIMIT) ++*next;
        cell->slot = *next - 1;
        if (*next > minor->limit) minor->limit = *next;
    }
    int line = major->first, slot = 0;
    for (size_t i = 0; i < count; ++i) {
        if (cells[i].line != INT_MIN) continue;
        for (;;) {
            if (line < major->limit && slot < used[line - major->first])
                slot = used[line - major->first];
            if (slot < minor->limit) break;
            slot = 0;
            if (line < GRID_TRACK_LIMIT) ++line;
        }
        cells[i] = (grid_cell){.line = line < GRID_TRACK_LIMIT ? line : GRID_TRACK_LIMIT - 1, .slot = slot++};
    }
    if (line >= major->limit) major->limit = line < GRID_TRACK_LIMIT ? line + 1 : GRID_TRACK_LIMIT;
    *out = cells;
    return 1;
}

/* The far track's outer edge includes all intervening gaps, including
 * any additional space distributed by content alignment. */
static grid_span grid_area_span(const grid_axis *axis, grid_range range) {
    grid_span first = axis->spans[axis->leading + range.first];
    grid_span last = axis->spans[axis->leading + range.limit - 1];
    return (grid_span){first.start, last.start - first.start + last.size, first.near_offset, last.far_offset};
}

static bool grid_item_ranges(const sb_style *grid, const sb_style *item, const grid_cell *cell,
                             grid_range *x, grid_range *y) {
    if (!cell) return grid_ranges(grid, item, x, y);
    int col = grid->grid_column_flow ? cell->line : cell->slot;
    int row = grid->grid_column_flow ? cell->slot : cell->line;
    int col_span = grid->grid_column_flow ? cell->line_span : cell->slot_span;
    int row_span = grid->grid_column_flow ? cell->slot_span : cell->line_span;
    *x = (grid_range){col, col + (col_span ? col_span : 1)};
    *y = (grid_range){row, row + (row_span ? row_span : 1)};
    return true;
}

/* A fully placed grid needs no occupancy matrix. Overlapping items paint
 * in order-modified document order, independent of the cells they cover. */
static int grid_placed_children(flow *f, const sb_node *container, const grid_axis *x_axis,
                                grid_axis *y_axis, const grid_cell *cells) {
    const sb_style *s = &container->style;
    int natural = y_axis->extent, height;
    if (resolve_content_height(f, s, natural, &height)) return -1;
    /* A max-height clamp can leave the intrinsically sized rows
     * overflowing. Only extra alignment space or a cyclic gutter needs
     * another track pass against the height of the container. */
    if (f->child_height < 0 && (height > natural || s->row_gap_percent)) {
        int64_t gap = gap_exact(f->layout, s->row_gap, s->row_gap_percent, height);
        if (grid_tracks(f->layout, y_axis, s->grid_rows, s->grid_row_min, s->grid_row_count,
                        height, gap, s->align_content, s->grid_auto_rows, s->grid_auto_row_count, NULL))
            return -1;
    }
    int dx = x_axis->extent > f->width ?
             content_offset(s->justify_content, f->width - x_axis->extent, x_axis->count, 0, false) : 0;
    int dy = y_axis->extent > height ?
             content_offset(s->align_content, height - y_axis->extent, y_axis->count, 0, false) : 0;
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        size_t i = item_node(f, pos);
        const sb_node *n = &f->doc->nodes[i];
        if (!n->tag || n->style.display == SB_NONE || n->style.position == SB_ABSOLUTE) continue;
        grid_range x, y;
        if (!grid_item_ranges(s, &n->style, cells, &x, &y))
            return error(f->layout, "unresolved grid area");
        if (cells) ++cells;
        grid_span column = grid_area_span(x_axis, x), row = grid_area_span(y_axis, y);
        flex_item item = {0};
        int bottom;
        if (absolute_before(f, i) || add(f->layout, f->y, row.size, &bottom) ||
            layout_grid_item(f, s, i, column, f->y, row, -1, false, &item) ||
            align_grid_item(f, &item, f->y, bottom) ||
            translate_commands(f->layout, item.first, item.after, dx, (int64_t)row.start + dy)) return -1;
    }
    if (add(f->layout, f->y, natural, &f->y)) return -1;
    return 1;
}

/* Divide on cumulative edges so an indivisible pixel is assigned once. */
static int grid_span_share(int amount, int index, int count) {
    int64_t start = (int64_t)amount * index + count / 2;
    return (int)((start + amount) / count - start / count);
}

/* Grow bases toward existing limits first. An empty auto track has no
 * finite limit yet. Share any excess across the entire span. */
static void grid_span_minimum(const bounds *tracks, const bool *occupied, const bool *automatic,
                              int count, int remaining, int *planned) {
    int room[SB_GRID_COLUMNS], added[SB_GRID_COLUMNS] = {0};
    for (int i = 0; i < count; ++i)
        room[i] = !automatic[i] ? 0 : occupied[i] ? tracks[i].max - tracks[i].min : INT_MAX;
    while (remaining) {
        int active = 0;
        for (int i = 0; i < count; ++i) active += room[i] > 0;
        if (!active) break;
        int amount = remaining, index = 0;
        for (int i = 0; i < count; ++i) if (room[i]) {
            int share = grid_span_share(amount, index++, active);
            if (share > room[i]) share = room[i];
            room[i] -= share;
            added[i] += share;
            remaining -= share;
        }
    }
    int auto_count = 0, index = 0;
    for (int i = 0; i < count; ++i) auto_count += automatic[i];
    for (int i = 0; i < count; ++i) if (automatic[i]) {
        int growth = added[i] + grid_span_share(remaining, index++, auto_count);
        if (growth > planned[i]) planned[i] = growth;
    }
}

/* Items with the same span length see the same starting sizes. Merge
 * competing increases by maximum, then advance to longer spans. */
static int grid_auto_spans(sb_layout *layout, grid_axis *axis, bool *occupied,
                           const bool *automatic, const int *fixed, int gap,
                           bounds spans[SB_GRID_COLUMNS][SB_GRID_COLUMNS]) {
    bounds tracks[SB_GRID_COLUMNS];
    for (int i = 0; i < axis->count; ++i)
        tracks[i] = automatic[i] ? axis->contributions[i] : (bounds){fixed[i], fixed[i]};
    for (int count = 2; count <= axis->count; ++count) {
        int planned[SB_GRID_COLUMNS] = {0};
        for (int start = 0; start + count <= axis->count; ++start) {
            bounds span = spans[start][count - 1];
            int64_t remaining = (int64_t)span.min - (int64_t)gap * (count - 1);
            for (int j = start; j < start + count; ++j) remaining -= tracks[j].min;
            if (remaining > 0)
                grid_span_minimum(tracks + start, occupied + start, automatic + start,
                                  count, (int)remaining, planned + start);
        }
        for (int i = 0; i < axis->count; ++i) {
            if (!automatic[i]) continue;
            if (nonnegative_size(layout, (int64_t)tracks[i].min + planned[i], &tracks[i].min)) return -1;
            if (tracks[i].max < tracks[i].min) tracks[i].max = tracks[i].min;
            planned[i] = 0;
        }
        for (int start = 0; start + count <= axis->count; ++start) {
            bounds span = spans[start][count - 1];
            int64_t remaining = (int64_t)span.max - (int64_t)gap * (count - 1);
            for (int j = start; j < start + count; ++j) remaining -= tracks[j].max;
            if (remaining <= 0) continue;
            int auto_count = 0, index = 0;
            for (int j = 0; j < count; ++j) auto_count += automatic[start + j];
            for (int j = 0; j < count; ++j) if (automatic[start + j]) {
                int growth = grid_span_share((int)remaining, index++, auto_count);
                if (growth > planned[start + j]) planned[start + j] = growth;
            }
        }
        for (int i = 0; i < axis->count; ++i) {
            if (!automatic[i]) continue;
            if (nonnegative_size(layout, (int64_t)tracks[i].max + planned[i], &tracks[i].max)) return -1;
            if (tracks[i].max) occupied[i] = true;
        }
    }
    for (int i = 0; i < axis->count; ++i)
        if (automatic[i]) axis->contributions[i] = tracks[i];
    return 0;
}

/* Auto columns and min-content floors take the largest outer contribution.
 * Measure simple content with the same intrinsic sizing used by blocks.
 * Percentages on the item cannot depend on the track being measured. */
static int grid_column_bases(flow *f, const sb_node *container, size_t rows, grid_axis *axis,
                             bool numbered, const grid_cell *cells) {
    const sb_style *s = &container->style;
    bool needs_bases = false;
    bool intrinsic_columns = intrinsic_width(s) || s->fit_content_width ||
                             (!s->width && (s->display == SB_INLINE_BLOCK || s->float_side));
    for (int i = 0; i < axis->count; ++i) {
        int value = grid_track_value(i - axis->leading, s->grid_columns, s->grid_count,
                                     s->grid_auto_columns, s->grid_auto_column_count);
        int low = grid_track_minimum(s, false, i - axis->leading);
        if (value == SB_GRID_AUTO || grid_content_track(value) || low == SB_GRID_FIT ||
            grid_content_track(low) || low == SB_GRID_AUTO) needs_bases = true;
    }
    if (intrinsic_columns) for (int j = 0; j < s->grid_auto_column_count; ++j)
        if (grid_cyclic_percentage(s->grid_auto_columns[j], s->grid_auto_columns[j + SB_GRID_COLUMNS]))
            needs_bases = true;
    bool has_mixed_flex_span = false, has_mixed_row_span = false;
    if (cells) {
        const grid_cell *cell = cells;
        for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
            const sb_node *n = &f->doc->nodes[item_node(f, pos)];
            if (!n->tag || n->style.display == SB_NONE || n->style.position == SB_ABSOLUTE) continue;
            int first = s->grid_column_flow ? cell->line : cell->slot;
            int span = s->grid_column_flow ? cell->line_span : cell->slot_span;
            if (!s->grid_column_flow && cell->line_span > 1) has_mixed_row_span = true;
            if (span > 1) for (int i = first; i < first + span; ++i)
                if (i >= 0 && i < s->grid_count && grid_mixed_flex_track(s->grid_columns[i]) &&
                    !s->grid_column_min[i]) has_mixed_flex_span = true;
            ++cell;
        }
    }
    if (has_mixed_row_span) for (int i = 0; i < s->grid_count; ++i)
        if (grid_mixed_flex_track(s->grid_columns[i]) && !s->grid_column_min[i])
            has_mixed_flex_span = true;
    axis->auto_floor = has_mixed_flex_span;
    if (!numbered) for (int i = 0; i < s->grid_count; ++i)
        if (grid_auto_floor(s->grid_columns[i], s->grid_column_min[i])) axis->auto_floor = true;
    if (axis->auto_floor) needs_bases = true;
    for (int i = 0; i < s->grid_count; ++i)
        if (s->grid_columns[i] == SB_GRID_AUTO || grid_content_track(s->grid_column_min[i]) ||
            grid_content_track(s->grid_columns[i]) || s->grid_column_min[i] == SB_GRID_FIT ||
            (intrinsic_columns && grid_cyclic_percentage(s->grid_columns[i], s->grid_column_min[i])))
            needs_bases = true;
    if (!needs_bases) return 0;
    size_t ordinal = 0;
    bool has_item[SB_GRID_COLUMNS] = {false};
    bool automatic[SB_GRID_COLUMNS] = {false}, supported[SB_GRID_COLUMNS] = {false};
    int fixed[SB_GRID_COLUMNS] = {0};
    bounds spans[SB_GRID_COLUMNS][SB_GRID_COLUMNS] = {0};
    bool allow_spans = numbered && (!cells || s->grid_column_flow) &&
                       axis->count <= SB_GRID_COLUMNS && !s->gap_percent;
    bool has_spans = false;
    if (allow_spans) for (int i = 0; i < axis->count; ++i) {
        int track = i - axis->leading;
        int value = grid_track_value(track, s->grid_columns, s->grid_count,
                                     s->grid_auto_columns, s->grid_auto_column_count);
        automatic[i] = value == SB_GRID_AUTO;
        bool plain = !grid_track_minimum(s, false, track);
        bool integer = value == SB_GRID_ZERO || (value < 0 && value > SB_GRID_FRACTION);
        supported[i] = automatic[i] || (plain && integer);
        if (supported[i] && !automatic[i] && value != SB_GRID_ZERO)
            fixed[i] = sb_scaled(f->layout, -value);
    }
    flow intrinsic = *f;
    intrinsic.width = 0;
    axis->contributions = sb_alloc(&f->layout->arena, (size_t)axis->count * sizeof(bounds));
    if (!axis->contributions) return -1;
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        size_t i = item_node(f, pos);
        const sb_node *n = &f->doc->nodes[i];
        if (!n->tag || n->style.display == SB_NONE || n->style.position == SB_ABSOLUTE) continue;
        size_t col;
        int span = 1;
        if (cells) {
            col = (size_t)(axis->leading + (container->style.grid_column_flow ? cells->line : cells->slot));
            span = container->style.grid_column_flow ? cells->line_span : cells->slot_span;
            ++cells;
            if (!span) span = 1;
        } else if (numbered) {
            grid_range x, y;
            if (!grid_ranges(s, &n->style, &x, &y)) continue;
            col = (size_t)(axis->leading + x.first);
            span = x.limit - x.first;
        } else {
            col = s->grid_column_flow ? ordinal / rows : ordinal % (size_t)axis->count;
            ++ordinal;
        }
        if (span > 1) {
            if (!allow_spans || col >= (size_t)axis->count || span > axis->count - (int)col) continue;
            bool valid = true, any_auto = false;
            for (int j = (int)col; j < (int)col + span; ++j) {
                if (!supported[j]) valid = false;
                if (automatic[j]) any_auto = true;
            }
            if (!valid || !any_auto) continue;
        }
        int track = (int)col - axis->leading;
        int track_min = grid_track_minimum(s, false, track);
        int track_max = grid_track_value(track, s->grid_columns, s->grid_count,
                                         s->grid_auto_columns, s->grid_auto_column_count);
        bool content_track = grid_content_track(track_min) || grid_content_track(track_max);
        bool auto_floor = track_min == SB_GRID_AUTO ||
                          (axis->auto_floor && track >= 0 && track < s->grid_count &&
                           grid_auto_floor(s->grid_columns[track], track_min));
        if (span == 1 && !content_track && track_min != SB_GRID_FIT && !auto_floor &&
            track_max != SB_GRID_AUTO && !(intrinsic_columns && grid_cyclic_percentage(track_max, track_min))) continue;
        if (auto_floor) {
            int minimum = 0, maximum = 0, padding[4], margins[4], edge, vertical;
            bounds limits;
            if (box_edges(f->layout, &n->style, 0, padding, &edge, &vertical) ||
                box_margins(f->layout, &n->style, 0, margins) ||
                width_bounds(f->layout, &n->style, 0, edge, &limits)) return -1;
            /* A percentage depending on the track being sized is cyclic.
             * Use the item's intrinsic contribution until placement. */
            if (!numbered && n->style.max_width < 0 && n->style.max_width != INT_MIN) limits.max = INT_MAX;
            if (n->style.width && (numbered || n->style.width > 0 || n->style.width == INT_MIN)) {
                if (resolved_width(f->layout, &n->style, n->style.width, 0, edge, &minimum)) return -1;
                if (n->style.border_box) minimum = content_limit(minimum, edge);
                minimum = constrained(minimum, limits);
            } else if (n->style.min_width) minimum = limits.min;
            else if ((!n->style.clip_overflow || n->style.overflow_clip_only) &&
                     !zero_intrinsic_content(f->doc, i)) {
                if ((!numbered || track_min == SB_GRID_AUTO) && simple_block_children(f->doc, n)) {
                    if (block_children_widths(&intrinsic, n, &minimum, &maximum)) return -1;
                } else if ((numbered || simple_intrinsic_text(f->doc, n)) &&
                           intrinsic_text_widths(&intrinsic, n, &minimum, &maximum)) return -1;
                if (minimum > limits.max) minimum = limits.max;
            }
            if (nonnegative_size(f->layout, (int64_t)minimum + edge + margins[1] + margins[3],
                                 &minimum)) return -1;
            if (track_min == SB_GRID_AUTO) {
                bool definite = n->style.width > 0 || n->style.width == INT_MIN;
                int floor;
                if (nonnegative_size(f->layout, (int64_t)limits.min + edge + margins[1] + margins[3], &floor) ||
                    grid_outer_minimum(f->layout, axis, (int)col, definite ? minimum : floor)) return -1;
            }
            bounds *c = &axis->contributions[col];
            if (minimum > c->min) c->min = minimum;
            if (intrinsic_columns && track_max >= SB_GRID_PERCENT) {
                int extra, base, preferred;
                if (flex_item_sizes(&intrinsic, i, &extra, &base, NULL, NULL, &preferred) ||
                    nonnegative_size(f->layout, (int64_t)preferred + extra, &maximum)) return -1;
                if (maximum > c->max) c->max = maximum;
                if (c->max < c->min) c->max = c->min;
            }
            continue;
        }
        int extra, base, preferred, minimum, maximum;
        if (flex_item_sizes(&intrinsic, i, &extra, &base, NULL, NULL, &preferred) ||
            nonnegative_size(f->layout, (int64_t)base + extra, &minimum) ||
            nonnegative_size(f->layout, (int64_t)preferred + extra, &maximum)) return -1;
        if (span > 1) {
            bounds *group = &spans[col][span - 1];
            if (minimum > group->min) group->min = minimum;
            if (maximum > group->max) group->max = maximum;
            has_spans = true;
            continue;
        }
        const sb_style *item = &n->style;
        if (track_min == SB_GRID_FIT && item->width <= 0 && item->width != INT_MIN &&
            (item->min_width || (item->clip_overflow && !item->overflow_clip_only))) {
            int padding[4], edge, vertical;
            bounds limits;
            if (box_edges(f->layout, item, 0, padding, &edge, &vertical) ||
                width_bounds(f->layout, item, 0, edge, &limits) ||
                nonnegative_size(f->layout, (int64_t)limits.min + extra, &minimum)) return -1;
        }
        bounds *c = &axis->contributions[col];
        if (col < SB_GRID_COLUMNS) has_item[col] = true;
        /* A min-content floor and max-content cap need both contributions.
         * A maximum below its minimum is floored in grid_tracks. */
        bool range = track_min == SB_GRID_MIN_CONTENT &&
                     (track_max == SB_GRID_MAX_CONTENT || track_max >= SB_GRID_PERCENT);
        if (track_min == SB_GRID_MAX_CONTENT || (!range && track_max == SB_GRID_MAX_CONTENT)) minimum = maximum;
        if (minimum > c->min) c->min = minimum;
        if ((!content_track || range) && maximum > c->max) c->max = maximum;
        if (c->max < c->min) c->max = c->min;
    }
    if (has_spans) {
        int gap;
        if (gap_pixels(f->layout, s->gap, s->gap_percent, 0, &gap)) return -1;
        return grid_auto_spans(f->layout, axis, has_item, automatic, fixed, gap, spans);
    }
    return 0;
}

/* Resolve placement once, before width constraints and auto margins.
 * The intrinsic and final passes must see the same implicit tracks. */
typedef struct {
    grid_axis x;
    size_t lines, children_count;
    int leading_rows, ratio_content[SB_GRID_COLUMNS];
    bool numbered, content_rows;
    grid_cell *cells;
} grid_plan;

/* Grid track sizing can depend on an item's resolved block size. For
 * a single definite row we can resolve a direct ratio child against the
 * item's content box, before distributing any spare inline space. */
static int grid_ratio_content(flow *f, size_t node, size_t col, int row_height, grid_plan *plan) {
    const sb_node *item = &f->doc->nodes[node];
    const sb_style *s = &item->style;
    if (!item->first || s->width || intrinsic_width(s) || s->fit_content_width ||
        s->grid || s->flex_row || s->ratio_width || s->margin_percent ||
        s->margin[0] == SB_MARGIN_AUTO || s->margin[2] == SB_MARGIN_AUTO ||
        (s->min_width < 0 && s->min_width != INT_MIN) ||
        (s->max_width < 0 && s->max_width != INT_MIN)) return 0;
    for (int j = 0; j < 4; ++j) if (s->padding[j] < 0) return 0;
    size_t child = 0;
    for (size_t i = item->first; i; i = f->doc->nodes[i].next) {
        const sb_node *n = &f->doc->nodes[i];
        if (n->style.display == SB_NONE || n->style.position == SB_ABSOLUTE) continue;
        if (!n->tag) {
            for (const char *t = n->text; *t; ++t) if (!whitespace((unsigned char)*t)) return 0;
            continue;
        }
        bool image = !strcmp(n->tag, "img");
        if (child || n->style.width || intrinsic_width(&n->style) || n->style.fit_content_width ||
            n->style.float_side || !n->style.height || !zero_intrinsic_content(f->doc, i) ||
            sb_control_node(n)) return 0;
        if (image) {
            if (!n->pixels || n->image_width <= 0 || n->image_height <= 0) return 0;
        } else if (n->style.display != SB_BLOCK || !n->style.ratio_width) return 0;
        child = i;
    }
    if (!child) return 0;
    flow inner = *f;
    inner.width = 0;
    inner.child_height = row_height;
    int padding[4], horizontal, vertical, height, margin[4];
    bounds limits;
    if (box_edges(f->layout, s, 0, padding, &horizontal, &vertical) ||
        box_margins(f->layout, s, 0, margin)) return -1;
    if (has_height(s->height, row_height)) {
        if (resolved_height(f->layout, s, s->height, row_height, vertical, &height) ||
            height_bounds(f->layout, s, row_height, vertical, &limits)) return -1;
        if (s->border_box) height = content_limit(height, vertical);
        height = constrained(height, limits);
    } else {
        if (item_alignment(&f->doc->nodes[f->block].style, s) != SB_ITEM_STRETCH) return 0;
        if (stretched_cross_size(&inner, s, &height)) return -1;
    }
    inner.child_height = height;
    int preferred, content, outer;
    int64_t extra;
    const sb_node *descendant = &f->doc->nodes[child];
    if (descendant->pixels) {
        int h, edge, top_bottom, sides[4];
        if (atomic_dimensions(f->layout, descendant, 0, height, &preferred, &h) ||
            box_edges(f->layout, &descendant->style, 0, padding, &edge, &top_bottom) ||
            box_margins(f->layout, &descendant->style, 0, sides)) return -1;
        extra = (int64_t)edge + sides[1] + sides[3];
    } else {
        int base, edges;
        if (flex_item_sizes(&inner, child, &edges, &base, NULL, NULL, &preferred)) return -1;
        extra = edges;
    }
    if (nonnegative_size(f->layout, preferred + extra, &content) ||
        width_bounds(f->layout, s, 0, horizontal, &limits)) return -1;
    plan->ratio_content[col] = constrained(content, limits);
    if (plan->x.contributions) {
        int edges;
        if (signed_coordinate(f->layout, (int64_t)horizontal + margin[1] + margin[3], &edges) ||
            nonnegative_size(f->layout, (int64_t)plan->ratio_content[col] + edges, &outer)) return -1;
        bounds *sizes = &plan->x.contributions[col];
        sizes->min = sizes->max = outer;
        const sb_style *grid = &f->doc->nodes[f->block].style;
        if ((col >= grid->grid_count || !grid_content_track(grid->grid_column_min[col])) &&
            (s->min_width || (s->clip_overflow && !s->overflow_clip_only)) &&
            nonnegative_size(f->layout, (int64_t)limits.min + edges, &sizes->min)) return -1;
    }
    return 0;
}

static int prepare_grid(flow *f, size_t node, grid_plan *plan) {
    const sb_node *container = &f->doc->nodes[node];
    const sb_style *style = &container->style;
    size_t i, columns = style->grid_count ? style->grid_count : 1;
    size_t children_count = 0;
    bool numbered = true, has_lines = false;
    grid_cell *cells = NULL;
    grid_range placed_columns = {0, style->grid_count}, placed_rows = {0, style->grid_row_count};
    if (columns > SB_GRID_COLUMNS || style->grid_row_count > SB_GRID_COLUMNS) return 0;
    if (container->tag && (!strcmp(container->tag, "ul") || !strcmp(container->tag, "ol"))) return 0;
    for (i = container->first; i; i = f->doc->nodes[i].next) {
        const sb_node *n = &f->doc->nodes[i];
        const char *s;
        if (n->style.display == SB_NONE) continue;
        if (!n->tag) {
            for (s = n->text; *s; ++s) if (!whitespace((unsigned char)*s)) return 0;
        } else if (n->style.display != SB_BLOCK ||
                   sb_control_node(n) || !strcmp(n->tag, "img") || !strcmp(n->tag, "br")) return 0;
        else if (n->style.position != SB_ABSOLUTE) {
            ++children_count;
            if (n->style.grid_negative || n->style.grid_row_start > 0 || n->style.grid_row_end > 0 ||
                n->style.grid_column_start > 0 || n->style.grid_column_end > 0 ||
                grid_auto_span(n->style.grid_column_start, n->style.grid_column_end,
                               n->style.grid_negative >> 2) > 1 ||
                grid_auto_span(n->style.grid_row_start, n->style.grid_row_end,
                               n->style.grid_negative) > 1) has_lines = true;
            grid_range x, y;
            if (!grid_ranges(&container->style, &n->style, &x, &y)) numbered = false;
            else {
                if (x.first < placed_columns.first) placed_columns.first = x.first;
                if (y.first < placed_rows.first) placed_rows.first = y.first;
                if (x.limit > placed_columns.limit) placed_columns.limit = x.limit;
                if (y.limit > placed_rows.limit) placed_rows.limit = y.limit;
            }
        }
    }
    if (!numbered && has_lines) {
        int locked = style->grid_column_flow ?
            grid_mixed_column_cells(f, container, children_count, &placed_columns, &placed_rows, &cells) :
            grid_mixed_cells(f, container, children_count, &placed_columns, &placed_rows, &cells);
        if (!locked) locked = grid_locked_cells(f, container, children_count, &placed_columns, &placed_rows, &cells);
        if (locked < 0) return -1;
        numbered = locked != 0;
    }
    /* The content-row pass records a row range for each item, so numbered
     * placement can survive an indefinite flexible row in these templates. */
    plan->content_rows = false;
    for (i = 0; i < style->grid_row_count; ++i)
        if (style->grid_rows[i] == SB_GRID_AUTO || grid_content_track(style->grid_row_min[i]) ||
            grid_content_track(style->grid_rows[i]) || style->grid_row_min[i] == SB_GRID_FIT ||
            (f->child_height < 0 && style->grid_row_min[i] &&
             grid_cyclic_percentage(style->grid_rows[i], style->grid_row_min[i])))
            plan->content_rows = true;
    numbered = numbered && children_count;
    /* Retain assigned lines when implicit rows need content measurement. */
    bool implicit_auto = !style->grid_auto_row_count &&
                         (placed_rows.first || placed_rows.limit > style->grid_row_count);
    if (numbered && f->child_height < 0) {
        for (i = 0; i < style->grid_row_count; ++i)
            if (!plan->content_rows &&
                (style->grid_rows[i] >= SB_GRID_PERCENT || flexible_track(style->grid_rows[i]))) numbered = false;
    }
    if (!numbered) cells = NULL;
    size_t lines = style->grid_row_count;
    bool by_column = style->grid_column_flow;
    if (numbered) {
        if (implicit_auto) plan->content_rows = true;
        lines = (size_t)(placed_rows.limit - placed_rows.first);
        columns = (size_t)(placed_columns.limit - placed_columns.first);
    } else if (by_column) {
        if (!lines && children_count) lines = 1;
        columns = lines ? children_count / lines + (children_count % lines != 0) : 0;
        if (columns < style->grid_count) columns = style->grid_count;
    } else {
        size_t needed = children_count / columns + (children_count % columns != 0);
        if (lines < needed) lines = needed;
        if (!children_count && !style->grid_count) columns = 0;
    }
    /* Patterned auto tracks need contributions even when placement falls
     * back to sequential order or the template exceeds the span limit. */
    bool implicit_rows = numbered ? (placed_rows.first < 0 || placed_rows.limit > style->grid_row_count) :
                                    lines > style->grid_row_count;
    if (implicit_rows) for (int j = 0; j < style->grid_auto_row_count; ++j)
        if (style->grid_auto_rows[j] == SB_GRID_AUTO || grid_content_track(style->grid_auto_rows[j]) ||
            style->grid_auto_rows[j + SB_GRID_COLUMNS] == SB_GRID_FIT ||
            style->grid_auto_rows[j + SB_GRID_COLUMNS] == SB_GRID_AUTO ||
            grid_content_track(style->grid_auto_rows[j + SB_GRID_COLUMNS]) ||
            (f->child_height < 0 && grid_cyclic_percentage(style->grid_auto_rows[j],
                                                          style->grid_auto_rows[j + SB_GRID_COLUMNS])))
            plan->content_rows = true;
    if (grid_axis_init(f->layout, &plan->x, columns, numbered ? -placed_columns.first : 0) ||
        grid_column_bases(f, container, lines, &plan->x, numbered, cells))
        return -1;
    for (i = 0; i < SB_GRID_COLUMNS; ++i) plan->ratio_content[i] = -1;
    if (!numbered && !by_column && children_count && lines == 1 &&
        (children_count == 1 || style->grid_row_count == 1)) {
        int row_height = f->child_height;
        if (style->grid_row_count == 1 && !style->grid_row_min[0]) {
            int track = style->grid_rows[0];
            if (track != SB_GRID_AUTO && !flexible_track(track) &&
                (track < SB_GRID_PERCENT || f->child_height >= 0)) {
                int64_t extent = grid_length(f->layout, track, f->child_height);
                if (nonnegative_size(f->layout, (extent + GRID_UNITS / 2) / GRID_UNITS,
                                     &row_height)) return -1;
            } else row_height = -1;
        } else if (style->grid_row_count || style->grid_auto_row_count ||
                   style->align_content != SB_JUSTIFY_STRETCH) row_height = -1;
        /* A single sequential row has one independent item per column.
         * Use the same order as the track measurement and placement passes. */
        if (row_height >= 0) {
            size_t col = 0;
            for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
                size_t item = item_node(f, pos);
                const sb_node *n = &f->doc->nodes[item];
                if (!n->tag || n->style.display == SB_NONE || n->style.position == SB_ABSOLUTE) continue;
                if (col >= columns || col >= SB_GRID_COLUMNS) return error(f->layout, "grid column overflow");
                if (grid_ratio_content(f, item, col++, row_height, plan)) return -1;
            }
        }
    }
    plan->lines = lines;
    plan->children_count = children_count;
    plan->leading_rows = numbered ? -placed_rows.first : 0;
    plan->numbered = numbered;
    plan->cells = cells;
    return 1;
}

/* CSS Grid 5.2. For fixed tracks and measured auto columns,
 * both intrinsic sizes exclude alignment and cyclic gaps. Pass zero
 * free space for min-content, unlimited space for max-content.
 * Percentage tracks and percentage bounds of minmax() act as
 * auto in this pass only. Flexible tracks keep the available-width fallback. */
static int grid_intrinsic_width(sb_layout *l, const sb_style *s, grid_axis *axis, bool maximum, int *width) {
    if (!axis->count) { *width = 0; return 0; }
    grid_axis intrinsic = *axis;
    intrinsic.intrinsic_minimum = !maximum;
    int32_t tracks[SB_GRID_COLUMNS], minima[SB_GRID_COLUMNS];
    for (int i = 0; i < axis->count; ++i) {
        int track = i - axis->leading;
        if (track >= 0 && track < s->grid_count) {
            int high = s->grid_columns[track], low = s->grid_column_min[track];
            if (grid_cyclic_percentage(high, low)) {
                if (low >= SB_GRID_PERCENT) {
                    low = SB_GRID_AUTO;
                    intrinsic.auto_floor = true;
                }
                if (high >= SB_GRID_PERCENT)
                    high = !low || low == SB_GRID_AUTO ? SB_GRID_AUTO : SB_GRID_MAX_CONTENT;
            } else if (high >= 0 && low != SB_GRID_FIT) return 0;
            tracks[track] = high;
            minima[track] = low;
        }
    }
    int64_t gap = gap_exact(l, s->gap, s->gap_percent, 0);
    if (grid_tracks(l, &intrinsic, tracks, minima, s->grid_count, maximum ? -1 : 0, gap,
                    SB_JUSTIFY_START, s->grid_auto_columns, s->grid_auto_column_count, NULL)) return -1;
    *width = intrinsic.extent;
    return 0;
}

/* Flexbox 9.2. Measure before distributing free space. Only flex items
 * request this pass, so measuring an implicit grid column cannot recurse
 * into another placement pass. Discard temporary row locks and ordering. */
static int grid_flex_widths(flow *parent, size_t node, int edges, int *minimum, int *preferred) {
    const sb_node *container = &parent->doc->nodes[node];
    const sb_style *s = &container->style;
    sb_layout temp = {.arena.view = parent->layout->arena.view, .zoom = parent->layout->zoom};
    flow f = {.layout = &temp, .doc = parent->doc, .block = node, .vertical_edges = edges,
              .height_basis = parent->child_height, .forced_height = -1, .child_height = -1};
    grid_plan plan;
    int result = -1;
    if ((definite_height(&f, s) && resolve_content_height(&f, s, 0, &f.child_height)) ||
        prepare_items(&f, container)) goto done;
    int ready = prepare_grid(&f, node, &plan);
    if (ready < 0) goto done;
    *preferred = -1;
    if (ready && grid_intrinsic_width(&temp, s, &plan.x, s->max_content_width, preferred)) goto done;
    if (*preferred < 0) { result = 1; goto done; } /* Unsupported grid, use block flow. */
    if (minimum && s->min_content_width) *minimum = *preferred;
    else if (minimum) {
        if (grid_intrinsic_width(&temp, s, &plan.x, false, minimum)) goto done;
    }
    result = 0;
done:
    sb_release(&temp.arena);
    return result;
}

/* For content-sized rows, lay out each item once at the resolved column
 * width. Keep its command range until every item in its row has contributed.
 * This also preserves paint order across columns and numbered placements. */
typedef struct {
    flex_item item;
    grid_range row;
} grid_pending_item;

/* Percentage heights contribute as auto while the track is indefinite.
 * Resolve the item's own box against its final area before self-alignment.
 * Descendants keep their measured geometry and may overflow the box. */
static int size_measured_grid_item(flow *f, flex_item *item, int height, int end) {
    const sb_style *s = &f->doc->nodes[item->node].style;
    if (!percent_height(s->height) && !item->stretch &&
        !percent_height(s->min_height) && !percent_height(s->max_height)) return 0;
    int edge, horizontal, padding[4], inner;
    bounds limits;
    if (box_edges(f->layout, s, item->base, padding, &horizontal, &edge) ||
        height_bounds(f->layout, s, height, edge, &limits)) return -1;
    inner = item->box.height - edge;
    if (percent_height(s->height)) {
        if (resolved_height(f->layout, s, s->height, height, edge, &inner)) return -1;
        if (s->border_box) inner = content_limit(inner, edge);
    } else if (item->stretch && nonnegative_size(f->layout, (int64_t)inner + end - item->bottom, &inner))
        return -1;
    item->stretch = false;
    int delta = constrained(inner, limits) - (item->box.height - edge);
    if (delta && (stretch_row_item(f->layout, &item->box, delta) ||
                  signed_coordinate(f->layout, (int64_t)item->bottom + delta, &item->bottom))) return -1;
    return 0;
}

static int grid_content_rows(flow *f, const sb_node *container, grid_plan *plan, grid_axis *rows) {
    const sb_style *s = &container->style;
    sb_layout *l = f->layout;
    int64_t gap = gap_exact(l, s->row_gap, s->row_gap_percent, 0);
    int measured[SB_GRID_COLUMNS] = {0};
    bounds spans[SB_GRID_COLUMNS][SB_GRID_COLUMNS] = {0};
    bool occupied[SB_GRID_COLUMNS] = {false}, automatic[SB_GRID_COLUMNS] = {false};
    bool supported[SB_GRID_COLUMNS] = {false};
    int fixed[SB_GRID_COLUMNS] = {0};
    bool allow_spans = plan->numbered && rows->count <= SB_GRID_COLUMNS && !s->row_gap_percent;
    bool has_spans = false;
    if (allow_spans) for (int i = 0; i < rows->count; ++i) {
        int track = i - rows->leading;
        int value = grid_track_value(track, s->grid_rows, s->grid_row_count,
                                     s->grid_auto_rows, s->grid_auto_row_count);
        automatic[i] = value == SB_GRID_AUTO;
        bool plain = !grid_track_minimum(s, true, track);
        bool integer = value == SB_GRID_ZERO || (value < 0 && value > SB_GRID_FRACTION);
        supported[i] = automatic[i] || (plain && integer);
        if (supported[i] && !automatic[i] && value != SB_GRID_ZERO)
            fixed[i] = sb_scaled(l, -value);
    }
    if (plan->children_count > SIZE_MAX / sizeof(grid_pending_item))
        return error(l, "too many grid items");
    grid_pending_item *pending = plan->children_count ?
        sb_alloc(&l->arena, plan->children_count * sizeof(*pending)) : NULL;
    if (plan->children_count && !pending) return -1;
    rows->contributions = sb_alloc(&l->arena, (size_t)rows->count * sizeof(bounds));
    if (!rows->contributions) return -1;
    size_t ordinal = 0;
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        size_t i = item_node(f, pos);
        const sb_node *n = &f->doc->nodes[i];
        if (!n->tag || n->style.display == SB_NONE || n->style.position == SB_ABSOLUTE) continue;
        grid_range x, y;
        if (plan->numbered) {
            const grid_cell *cell = plan->cells ? plan->cells + ordinal : NULL;
            if (!grid_item_ranges(s, &n->style, cell, &x, &y)) return error(l, "unresolved grid area");
        } else {
            size_t cols = (size_t)plan->x.count;
            int col = (int)(s->grid_column_flow ? ordinal / plan->lines : ordinal % cols);
            int row = (int)(s->grid_column_flow ? ordinal % plan->lines : ordinal / cols);
            x = (grid_range){col, col + 1};
            y = (grid_range){row, row + 1};
        }
        grid_pending_item *p = &pending[ordinal++];
        p->row = y;
        grid_span column = grid_area_span(&plan->x, x);
        if (absolute_before(f, i) || layout_grid_item(f, s, i, column, f->y, (grid_span){.size = -1}, -1, true, &p->item)) return -1;
        int size;
        if (nonnegative_size(l, (int64_t)p->item.bottom - f->y, &size)) return -1;
        int start = rows->leading + y.first, span = y.limit - y.first;
        if (span > 1) {
            if (!allow_spans || start < 0 || start >= rows->count || span > rows->count - start) continue;
            bool valid = true, any_auto = false;
            for (int j = start; j < start + span; ++j) {
                if (!supported[j]) valid = false;
                if (automatic[j]) any_auto = true;
            }
            if (!valid || !any_auto) continue;
            bounds *group = &spans[start][span - 1];
            if (size > group->min) group->min = group->max = size;
            has_spans = true;
            continue;
        }
        int value = grid_track_value(y.first, s->grid_rows, s->grid_row_count,
                                     s->grid_auto_rows, s->grid_auto_row_count);
        int low = grid_track_minimum(s, true, y.first);
        bool implicit = y.first < 0 || y.first >= s->grid_row_count;
        bool automatic_floor = low == SB_GRID_FIT || low == SB_GRID_AUTO;
        if (value == SB_GRID_AUTO || (!automatic_floor && implicit &&
            (grid_content_track(low) || grid_content_track(value) || value >= SB_GRID_PERCENT))) {
            bounds *b = &rows->contributions[rows->leading + y.first];
            if (start >= 0 && start < SB_GRID_COLUMNS) occupied[start] = true;
            if (size > b->max) b->min = b->max = size;
        } else if (automatic_floor) {
            bounds *b = &rows->contributions[start];
            int minimum = size;
            const sb_style *item = &n->style;
            bool definite = has_height(item->height, -1);
            bool limited = !definite && (item->min_height || (item->clip_overflow && !item->overflow_clip_only));
            if (limited || low == SB_GRID_AUTO) {
                int padding[4], margins[4], horizontal, edge, floor;
                bounds limits;
                if (box_edges(l, item, column.size, padding, &horizontal, &edge) ||
                    box_margins(l, item, column.size, margins) ||
                    height_bounds(l, item, -1, edge, &limits) ||
                    nonnegative_size(l, (int64_t)limits.min + edge + margins[0] + margins[2], &floor)) return -1;
                if (limited) minimum = floor;
                if (low == SB_GRID_AUTO && grid_outer_minimum(l, rows, start, definite ? size : floor)) return -1;
            }
            if (!implicit && size > measured[y.first]) measured[y.first] = size;
            if (minimum > b->min) b->min = minimum;
            if (size > b->max) b->max = size;
        } else if (y.first >= 0 && y.first < s->grid_row_count &&
                   (value >= SB_GRID_PERCENT || flexible_track(value) || grid_content_track(value) ||
                    grid_content_track(s->grid_row_min[y.first])) &&
                   size > measured[y.first]) measured[y.first] = size;
    }
    if (has_spans) {
        int span_gap;
        if (gap_pixels(l, s->row_gap, s->row_gap_percent, 0, &span_gap) ||
            grid_auto_spans(l, rows, occupied, automatic, fixed, span_gap, spans)) return -1;
    }
    int height = f->child_height;
    if (height < 0) {
        if (grid_tracks(l, rows, s->grid_rows, s->grid_row_min, s->grid_row_count, -1, gap,
                        SB_JUSTIFY_START, s->grid_auto_rows, s->grid_auto_row_count, measured) ||
            resolve_content_height(f, s, rows->extent, &height)) return -1;
    }
    if (s->row_gap_percent) gap = gap_exact(l, s->row_gap, true, height);
    if (grid_tracks(l, rows, s->grid_rows, s->grid_row_min, s->grid_row_count, height, gap,
                    s->align_content, s->grid_auto_rows, s->grid_auto_row_count, measured)) return -1;
    int dx = plan->x.extent > f->width ?
        content_offset(s->justify_content, f->width - plan->x.extent, plan->x.count, 0, false) : 0;
    int dy = rows->extent > height ?
        content_offset(s->align_content, height - rows->extent, rows->count, 0, false) : 0;
    for (size_t k = 0; k < ordinal; ++k) {
        flex_item *item = &pending[k].item;
        grid_span row = grid_area_span(rows, pending[k].row);
        int end;
        if (add(l, f->y, row.size, &end) || size_measured_grid_item(f, item, row.size, end) ||
            align_grid_item(f, item, f->y, end) ||
            translate_commands(l, item->first, item->after, dx, (int64_t)row.start + dy)) return -1;
    }
    if (add(l, f->y, height, &f->y)) return -1;
    return 1;
}

/* CSS Grid §6.6. Measure simple items with automatic minima at their
 * actual column width before dividing a definite height. Discard the
 * measurement commands so percentage descendants use the final row.
 * Nested grids never enter this measurement pass. */
static int grid_auto_row_bases(flow *f, const sb_node *container, const grid_plan *plan, grid_axis *axis, int *bases) {
    const sb_style *grid = &container->style;
    size_t ordinal = 0;
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        size_t i = item_node(f, pos);
        const sb_node *n = &f->doc->nodes[i];
        const sb_style *s = &n->style;
        if (!n->tag || s->display == SB_NONE || s->position == SB_ABSOLUTE) continue;
        size_t row = grid->grid_column_flow ? ordinal % plan->lines : ordinal / plan->x.count;
        size_t col = grid->grid_column_flow ? ordinal / plan->lines : ordinal % plan->x.count;
        ++ordinal;
        if (row >= grid->grid_row_count || !grid_auto_floor(grid->grid_rows[row], grid->grid_row_min[row])) continue;
        grid_span column = plan->x.spans[col];
        int width = column.size, padding[4], margins[4], horizontal, vertical, height = 0;
        bounds limits;
        if (box_edges(f->layout, s, width, padding, &horizontal, &vertical) ||
            box_margins(f->layout, s, width, margins) ||
            height_bounds(f->layout, s, -1, vertical, &limits)) return -1;
        if (has_height(s->height, -1)) {
            if (resolved_height(f->layout, s, s->height, -1, vertical, &height)) return -1;
            if (s->border_box) height = content_limit(height, vertical);
        } else if (!s->min_height && (!s->clip_overflow || s->overflow_clip_only) &&
                   !s->grid && !s->flex_row && !s->flex_column && !s->ratio_width &&
                   !sb_control_node(n) && !zero_intrinsic_content(f->doc, i) &&
                   (simple_intrinsic_text(f->doc, n) || simple_block_children(f->doc, n))) {
            sb_layout scratch = {.arena.view = f->layout->arena.view, .width = f->layout->width,
                                 .zoom = f->layout->zoom, .canvas_source = f->layout->canvas_source};
            flow probe = *f;
            probe.layout = &scratch;
            flex_item item = {0};
            int failed = layout_grid_item(&probe, grid, i, column, 0, (grid_span){.size = -1}, -1, false, &item);
            sb_release(&scratch.arena);
            if (failed) return -1;
            height = content_limit(item.box.height, vertical);
        }
        height = constrained(height, limits);
        if (nonnegative_size(f->layout, (int64_t)height + vertical + margins[0] + margins[2], &height))
            return -1;
        if (grid->grid_row_min[row] == SB_GRID_AUTO) {
            int floor;
            if (nonnegative_size(f->layout, (int64_t)limits.min + vertical + margins[0] + margins[2], &floor) ||
                grid_outer_minimum(f->layout, axis, (int)row, has_height(s->height, -1) ? height : floor)) return -1;
        }
        if (height > bases[row]) bases[row] = height;
    }
    return 0;
}

static int grid_children(flow *f, size_t node, grid_plan *plan) {
    const sb_node *container = &f->doc->nodes[node];
    const sb_style *style = &container->style;
    grid_axis *x_axis = &plan->x, y_axis;
    size_t i, columns = (size_t)x_axis->count, col = 0, row_index = 0;
    size_t lines = plan->lines, children_count = plan->children_count;
    int row_gap = f->row_gap;
    int row_y = f->y, row_bottom = f->y, end = f->y;
    bool have_row = false, numbered = plan->numbered, by_column = style->grid_column_flow;
    grid_cell *cells = plan->cells;
    flex_item row[SB_GRID_COLUMNS] = {{0}};
    grid_row *pending = NULL;
    bool patterned = lines > style->grid_row_count && style->grid_auto_row_count;
    bool complete = lines && (lines == style->grid_row_count || patterned);
    bool definite_rows = complete && f->child_height >= 0;
    bool cyclic = false;
    if (!numbered && complete && !definite_rows) {
        for (i = 0; i < style->grid_row_count; ++i)
            if (style->grid_rows[i] >= SB_GRID_PERCENT ||
                (style->grid_rows[i] < 0 && style->grid_row_min[i] && style->row_gap_percent)) cyclic = true;
        for (i = 0; i < style->grid_auto_row_count && i + style->grid_row_count < lines; ++i)
            if (style->grid_auto_rows[i] >= SB_GRID_PERCENT) cyclic = true;
    }
    bool measured = false;
    if (!definite_rows)
        for (i = 0; i < style->grid_row_count; ++i)
            if (flexible_track(style->grid_rows[i])) measured = true;
    bool defer = cyclic || measured || f->child_height >= 0 || has_height(style->max_height, f->height_basis) ||
                 has_height(style->min_height, f->height_basis) ||
                 (style->row_gap_percent && style->row_gap);
    /* A grid of fixed rows can resolve its edges even without a definite
     * height. Reusing those edges avoids rounding each gap independently. */
    bool fixed_rows = complete && !definite_rows && !cyclic && !measured && !style->row_gap_percent;
    int64_t column_spacing = gap_exact(f->layout, style->gap, style->gap_percent, f->width);
    int64_t row_spacing = definite_rows || fixed_rows ?
        gap_exact(f->layout, style->row_gap, style->row_gap_percent, f->child_height) :
        (int64_t)row_gap * 10000;
    if (grid_axis_init(f->layout, &y_axis, patterned || plan->content_rows ? lines : style->grid_row_count, plan->leading_rows) ||
        grid_tracks(f->layout, x_axis, style->grid_columns,
                    style->grid_column_min, style->grid_count, f->width, column_spacing,
                    style->justify_content, style->grid_auto_columns, style->grid_auto_column_count, NULL))
        return -1;
    for (i = 0; i < columns; ++i)
        if (add(f->layout, f->x, x_axis->spans[i].start, &x_axis->spans[i].start)) return -1;
    if (plan->content_rows) return grid_content_rows(f, container, plan, &y_axis);
    int bases[SB_GRID_COLUMNS] = {0};
    if (definite_rows && !numbered)
        for (i = 0; i < style->grid_row_count; ++i)
            if (grid_auto_floor(style->grid_rows[i], style->grid_row_min[i])) {
                if (grid_auto_row_bases(f, container, plan, &y_axis, bases)) return -1;
                break;
            }
    if (grid_tracks(f->layout, &y_axis, style->grid_rows, style->grid_row_min,
                    style->grid_row_count, f->child_height, row_spacing,
                    definite_rows ? style->align_content : SB_JUSTIFY_START,
                    style->grid_auto_rows, style->grid_auto_row_count, definite_rows ? bases : NULL))
        return -1;
    if (measured)
        for (i = 0; i < style->grid_row_count; ++i)
            if (flexible_track(style->grid_rows[i])) y_axis.spans[i].size = -1;
    if (numbered) return grid_placed_children(f, container, x_axis, &y_axis, cells);
    int dx = x_axis->extent > f->width ?
             content_offset(style->justify_content, f->width - x_axis->extent, x_axis->count, 0, false) : 0;
    int track_height = y_axis.count ? y_axis.spans[0].size :
                       plan->ratio_content[0] >= 0 ? f->child_height : -1;
    /* A later column may increase an earlier row's height. Keep the
     * command ranges by row, but emit in order-modified document order. */
    grid_row *placed[SB_GRID_COLUMNS];
    if (by_column) {
        if (!y_axis.count && style->align_content == SB_JUSTIFY_STRETCH)
            track_height = f->child_height;
        for (i = 0; i < lines; ++i) {
            size_t count = i < children_count ? 1 + (children_count - 1 - i) / lines : 0;
            if (count > (SIZE_MAX - sizeof(grid_row)) / sizeof(flex_item))
                return error(f->layout, "too many grid items");
            grid_row *r = sb_alloc(&f->layout->arena, sizeof *r + count * sizeof(flex_item));
            if (!r) return -1;
            r->previous = pending; r->count = count; r->top = r->end = f->y;
            int height = y_axis.count ? y_axis.spans[i].size : track_height;
            if (height >= 0 && add(f->layout, f->y, height, &r->end)) return -1;
            placed[i] = pending = r;
        }
    }
    for (size_t pos = first_item(f, container); pos; pos = next_item(f, pos)) {
        i = item_node(f, pos);
        const sb_node *n = &f->doc->nodes[i];
        if (!n->tag || n->style.display == SB_NONE || n->style.position == SB_ABSOLUTE) continue;
        if (absolute_before(f, i)) return -1;
        if (by_column) {
            if (y_axis.count) track_height = y_axis.spans[row_index].size;
        } else if (col == columns) {
            if (finish_grid_row(f, defer, track_height, row, col, row_y, row_bottom, &end, &pending)) return -1;
            ++row_index;
            if (fixed_rows) {
                if (add(f->layout, f->y, y_axis.spans[row_index].start, &row_y)) return -1;
            } else if (add(f->layout, end, row_gap, &row_y)) return -1;
            track_height = row_index < (size_t)y_axis.count ? y_axis.spans[row_index].size : -1;
            row_bottom = row_y; col = 0; have_row = true;
        }
        flex_item *item = by_column ? &placed[row_index]->items[col] : &row[col];
        grid_span column = x_axis->spans[col];
        int intrinsic = col < SB_GRID_COLUMNS ? plan->ratio_content[col] : -1;
        grid_span area = row_index < (size_t)y_axis.count ? y_axis.spans[row_index] :
                         (grid_span){.size = track_height};
        if (layout_grid_item(f, style, i, column, row_y, area, intrinsic, false, item) ||
            (dx && translate_commands(f->layout, item->first, item->after, dx, 0))) return -1;
        int bottom = item->bottom;
        if (by_column) {
            grid_row *r = placed[row_index];
            if (track_height < 0 && bottom > r->end) r->end = bottom;
            if (++row_index == lines) { row_index = 0; ++col; }
        } else {
            if (bottom > row_bottom) row_bottom = bottom;
            ++col;
        }
    }
    if (by_column) {
        if (fixed_rows) {
            if (add(f->layout, f->y, y_axis.extent, &end)) return -1;
        } else for (i = 0; i < lines; ++i) {
            if ((i && add(f->layout, end, row_gap, &end)) ||
                add(f->layout, end, placed[i]->end - placed[i]->top, &end)) return -1;
        }
        row_index = lines;
        have_row = lines != 0;
    } else if (col) {
        if (finish_grid_row(f, defer, track_height, row, col, row_y, row_bottom, &end, &pending)) return -1;
        ++row_index; have_row = true;
    }
    while (row_index < style->grid_row_count) {
        if (fixed_rows) {
            if (add(f->layout, f->y, y_axis.spans[row_index].start, &row_y)) return -1;
        } else if (have_row && add(f->layout, end, row_gap, &row_y)) return -1;
        if (finish_grid_row(f, defer, y_axis.spans[row_index++].size, row, 0, row_y, row_y, &end, &pending)) return -1;
        have_row = true;
    }
    if (pending && position_grid_rows(f, style, pending, row_index, &end,
                                      definite_rows || cyclic || fixed_rows ? &y_axis : NULL, measured, cyclic)) return -1;
    f->y = have_row ? end : f->y;
    return 1;
}
/* CSS 2.2 §8.3.1. Only an in-flow block can share its parent's top
 * edge. Collapsible spaces before it do not generate a line box. */
static size_t first_top_block(const sb_document *doc, size_t parent, bool *floats) {
    const sb_node *p = &doc->nodes[parent];
    const sb_style *s = &p->style;
    if (!parent || s->display != SB_BLOCK || s->flex_row || s->grid ||
        s->flow_root || (s->clip_overflow && !s->overflow_clip_only) ||
        s->position == SB_ABSOLUTE || s->float_side || sb_border_width(s, 0) ||
        list_item(p)) return 0;
    for (size_t i = p->first; i; i = doc->nodes[i].next) {
        const sb_node *n = &doc->nodes[i];
        if (n->style.display == SB_NONE || n->style.position == SB_ABSOLUTE) continue;
        if (!n->tag) {
            for (const char *t = n->text; *t; ++t)
                if (n->style.pre || (n->style.pre_line && *t == '\n') ||
                    !whitespace((unsigned char)*t)) return 0;
            continue;
        }
        if (sb_control_node(n) || !strcmp(n->tag, "br")) return 0;
        if (n->style.float_side) { *floats = true; continue; }
        if (n->style.display == SB_INLINE && !n->style.pre && !n->style.pre_line &&
            !n->style.border && !n->style.padding[1] && !n->style.padding[3] &&
            !n->style.margin[1] && !n->style.margin[3] &&
            (!n->first || (!doc->nodes[n->first].tag && !doc->nodes[n->first].next)) &&
            empty_inline(doc, i)) continue;
        /* Defer cases that might require clearance until float placement. */
        if (n->style.display != SB_BLOCK || (*floats && n->style.clear_side) ||
            !strcmp(n->tag, "img") || list_item(n)) return 0;
        return i;
    }
    return 0;
}

/* Resolve the entire adjoining set before emitting backgrounds, clips
 * or float exclusions. Retain each sign's extremum across the chain.
 * Descendants consume the precomputed edges once, without rescanning
 * the rest of the chain or adding the same margin to natural height. */
static int leading_margin(flow *f, int width, int padding_top, int *top) {
    const flow *parent = f->parent;
    if (!parent) return 0;
    bool floats = f->floats->count != 0;
    if (parent->adjoining_child == f->block) {
        *top = 0;
        if (parent->adjoining_end != f->block) {
            f->adjoining_child = first_top_block(f->doc, f->block, &floats);
            f->adjoining_end = parent->adjoining_end;
        }
        return 0;
    }
    const sb_style *container = &f->doc->nodes[parent->block].style;
    int positive = *top > 0 ? *top : 0, negative = *top < 0 ? *top : 0;
    if (parent->joining_sibling) {
        if (parent->sibling_positive > positive) positive = parent->sibling_positive;
        if (parent->sibling_negative < negative) negative = parent->sibling_negative;
    }
    int own_positive = positive, own_negative = negative;
    if (padding_top || container->grid || container->flex_row) {
        f->top_positive = positive; f->top_negative = negative;
        *top = positive + negative;
        return 0;
    }
    size_t child = first_top_block(f->doc, f->block, &floats);
    f->adjoining_child = child;
    bool known_width = true;
    while (child) {
        const sb_style *s = &f->doc->nodes[child].style;
        int margins[4];
        /* Intrinsic sizing may need a separate formatting pass. Absolute
         * top margins still join across such a box, but do not guess a
         * percentage basis or split an unresolved set partway through. */
        if (!known_width && ((s->margin_percent & 1u) || s->padding[0] < 0)) {
            f->adjoining_child = f->adjoining_end = 0;
            f->top_positive = own_positive; f->top_negative = own_negative;
            *top = own_positive + own_negative;
            return 0;
        }
        if (box_margins(f->layout, s, known_width ? width : 0, margins)) return -1;
        if (margins[0] > positive) positive = margins[0];
        if (margins[0] < negative) negative = margins[0];
        f->adjoining_end = child;
        size_t next = first_top_block(f->doc, child, &floats);
        if (!next) break;
        if (!known_width) {
            if (s->padding[0]) break;
            child = next;
            continue;
        }
        /* Resolve deeper percentage margins against their own block. */
        int padding[4], horizontal, vertical, inner;
        bounds limits;
        if (box_edges(f->layout, s, width, padding, &horizontal, &vertical)) return -1;
        if (padding[0]) break;
        if ((!s->width && s->ratio_width) || s->fit_content_width || intrinsic_width(s)) {
            known_width = false;
            child = next;
            continue;
        }
        if (width_bounds(f->layout, s, width, horizontal, &limits)) return -1;
        if (s->width) {
            if (resolved_width(f->layout, s, s->width, width, horizontal, &inner)) return -1;
            if (s->border_box) inner = content_limit(inner, horizontal);
        } else if (nonnegative_size(f->layout, (int64_t)width - margins[1] -
                                    margins[3] - horizontal, &inner)) return -1;
        width = constrained(inner, limits);
        child = next;
    }
    f->top_positive = positive; f->top_negative = negative;
    *top = positive + negative;
    return 0;
}
static int block(sb_layout *l, const sb_document *doc, size_t node,
                 int x, int width, int y, int *bottom, const char *marker_label, int gutter,
                 int percentage_basis, int height_basis, block_size forced,
                 block_geometry *geometry, float_context *inherited, flow *parent) {
    int forced_content_width = forced.width, forced_content_height = forced.height;
    const sb_style *style = &doc->nodes[node].style;
    int padding[4], horizontal, vertical, padding_width, padding_height, border[4];
    border_edges(l, style, border);
    int inner_x, inner_y, inner_width, outer_width, end, box_y, box_x;
    int ml, mr, mt, mb, specified, extra;
    int image_width = 0, image_height = 0, content_height, clip_x, clip_y, clip_width;
    bool replaced = doc->nodes[node].tag && !strcmp(doc->nodes[node].tag, "img") &&
                    doc->nodes[node].pixels && doc->nodes[node].image_width > 0 &&
                    doc->nodes[node].image_height > 0;
    size_t fill = SIZE_MAX, clip, border_first = SIZE_MAX, marker_index = SIZE_MAX, i;
    sb_metrics strut;
    flow f = {0};
    f.parent = parent;
    if (parent && !parent->item_clip) {
        const sb_style *outer = &doc->nodes[parent->block].style;
        f.first_item_baseline = outer->display == SB_INLINE_BLOCK && (outer->flex_row || outer->grid);
        f.last_item_baseline = outer->display == SB_INLINE_BLOCK && !outer->flex_row && !outer->grid;
    }
    /* Preserve existing formatting-context handling for floats, flex and grid;
     * propagation across their item placement needs separate verification. */
    f.containing = !parent || style->position != SB_STATIC || style->grid ||
                   style->flex_row || style->float_side ? &f : parent->containing;
    bool item_layout = false;
    sb_layer *initial_layers = l->layers;
    float_context local = {0};
    f.floats = inherited ? inherited : &local;
    size_t initial_floats = f.floats->count;
    if (box_edges(l, style, percentage_basis, padding, &horizontal, &vertical)) return -1;
    if (add(l, padding[1], padding[3], &padding_width) ||
        add(l, padding[0], padding[2], &padding_height)) return -1;
    size_t first = l->count;
    int margins[4];
    if (box_margins(l, style, percentage_basis, margins)) return -1;
    ml = margins[3]; mr = margins[1]; mt = margins[0]; mb = margins[2];
    f.layout = l; f.doc = doc;
    f.block = node; f.vertical_edges = vertical; f.forced_height = forced_content_height;
    /* In-flow descendants resolve percentages only against a definite
     * content height. A minimum alone cannot make this box definite. */
    f.height_basis = height_basis;
    f.child_height = -1;
    if (forced.constrained_y) f.raw_height = f.child_height = forced.height;
    else if (!replaced && definite_height(&f, style) &&
        resolve_content_height(&f, style, 0, &f.child_height)) return -1;
    grid_plan plan;
    int grid_ready = 0;
    if (!replaced && (style->grid || style->flex_row) &&
        prepare_items(&f, &doc->nodes[node])) return -1;
    if (!replaced && style->grid) {
        grid_ready = prepare_grid(&f, node, &plan);
        if (grid_ready < 0) return -1;
    }
    if (grid_ready && forced_content_width < 0 && (style->fit_content_width ||
        ((style->display == SB_INLINE_BLOCK || style->float_side) &&
         !style->width && !intrinsic_width(style)))) {
        int minimum = -1, maximum = -1, available;
        if (grid_intrinsic_width(l, style, &plan.x, false, &minimum) ||
            grid_intrinsic_width(l, style, &plan.x, true, &maximum) ||
            nonnegative_size(l, (int64_t)width - ml - mr - horizontal, &available)) return -1;
        if (minimum >= 0 && maximum >= 0)
            forced_content_width = constrained(available, (bounds){minimum, maximum});
    } else if (!replaced && forced_content_width < 0 && intrinsic_width(style)) {
        if (grid_ready) {
            if (grid_intrinsic_width(l, style, &plan.x, style->max_content_width, &forced_content_width)) return -1;
        } else if (fit_auto_width(&f, node, INT_MAX, percentage_basis, &forced_content_width)) return -1;
    }
    if (replaced) {
        if (atomic_dimensions(l, &doc->nodes[node], percentage_basis, height_basis, &image_width, &image_height)) return -1;
        if (forced_content_width >= 0 && parent && parent->doc->nodes[parent->block].style.flex_row) {
            const sb_style *container = &parent->doc->nodes[parent->block].style;
            bool flexible = flexible_flex_image(parent, &doc->nodes[node], container);
            if (flexible) {
                image_width = forced_content_width;
                if (image_transfer(l, &doc->nodes[node], true, image_width,
                                   horizontal, vertical, &image_height)) return -1;
            }
            if ((flexible || fixed_flex_image(parent, &doc->nodes[node], container)) &&
                !container->flex_wrap && parent->child_height >= 0 && !style->height &&
                item_alignment(container, style) == SB_ITEM_STRETCH &&
                stretched_cross_size(parent, style, &image_height)) return -1;
        }
        inner_width = image_width;
    } else if (forced_content_width >= 0) {
        inner_width = forced_content_width;
    } else if (style->width) {
        if (resolved_width(l, style, style->width, percentage_basis, horizontal, &specified)) return -1;
        inner_width = style->border_box ? (specified > horizontal ? specified - horizontal : 0) : specified;
    } else if (style->ratio_width && f.child_height >= 0) {
        if (aspect_width(l, style, f.child_height, forced_content_height < 0 ? height_basis : -1,
                         vertical, horizontal, &inner_width)) return -1;
    } else {
        int64_t remaining = (int64_t)width - ml - mr - (int64_t)horizontal;
        if (nonnegative_size(l, remaining, &inner_width)) return -1;
    }
    if (!replaced && !forced.constrained_x) {
        bounds limits;
        if (width_bounds(l, style, percentage_basis, horizontal, &limits)) return -1;
        if (style->ratio_width && !style->width && (!parent ||
            (!doc->nodes[parent->block].style.flex_row && !doc->nodes[parent->block].style.grid))) {
            /* Transfer block-axis constraints before clamping to explicit
             * inline-axis limits. An intrinsic width can use a definite
             * height even when its ordinary content contribution is zero. */
            if (f.child_height >= 0) {
                if (forced_content_width >= 0 &&
                    aspect_width(l, style, f.child_height, forced_content_height < 0 ? height_basis : -1,
                                 vertical, horizontal, &inner_width)) return -1;
                if (!style->min_width && (!style->clip_overflow || style->overflow_clip_only)) {
                    int minimum = -1;
                    if (fit_auto_width(&f, node, 0, percentage_basis, &minimum)) return -1;
                    if (minimum > inner_width) inner_width = minimum;
                }
            } else if (style->min_height || style->max_height) {
                bounds cross;
                if (height_bounds(l, style, height_basis, vertical, &cross)) return -1;
                if (cross.max < INT_MAX) {
                    int cap;
                    if (aspect_transfer(l, style, false, cross.max, vertical, horizontal, &cap)) return -1;
                    if (inner_width > cap) inner_width = cap;
                }
                if (cross.min) {
                    int floor;
                    if (aspect_transfer(l, style, false, cross.min, vertical, horizontal, &floor)) return -1;
                    if (inner_width < floor) inner_width = floor;
                }
            }
        }
        inner_width = constrained(inner_width, limits);
        if (style->ratio_width && f.child_height < 0) {
            int preferred;
            if (aspect_transfer(l, style, true, inner_width, horizontal, vertical, &preferred) ||
                resolve_content_height(&f, style, preferred, &f.child_height)) return -1;
            f.ratio_height = true;
        }
    }
    if (add(l, inner_width, horizontal, &outer_width)) return -1;
    if (nonnegative_size(l, (int64_t)width - ml - mr - outer_width, &extra)) return -1;
    if (style->display == SB_INLINE_BLOCK) extra = 0;
    if (style->margin[3] == SB_MARGIN_AUTO && style->margin[1] == SB_MARGIN_AUTO) ml += (int)centered_offset(extra);
    else if (style->margin[3] == SB_MARGIN_AUTO) ml += extra;
    if (!replaced && leading_margin(&f, inner_width, padding[0], &mt)) return -1;
    /* Lay out off-page boxes at a nonnegative origin. Translate their
     * entire command range together, keeping nested clips in sync. */
    int dx = 0, dy = 0;
    if (signed_coordinate(l, (int64_t)x + ml, &box_x) ||
        signed_coordinate(l, (int64_t)y + mt, &box_y)) return -1;
    if (box_x < 0) { dx = box_x; box_x = 0; }
    if (box_y < 0) { dy = box_y; box_y = 0; }
    if (add(l, box_x, outer_width, &specified) ||
        add(l, box_x, border[3], &inner_x) || add(l, inner_x, padding[3], &inner_x) ||
        add(l, box_y, border[0], &inner_y) || add(l, inner_y, padding[0], &inner_y)) return -1;
    if (sb_paints_background(style) && l->canvas_source != node + 1) {
        fill = l->count;
        if (emit_background(l, style, node, box_x, box_y, outer_width, 0)) return -1;
    }
    if (style->border && reserve_border(l, style, node, box_x, box_y, &border_first)) return -1;
    if (marker_label) {
        size_t n = strlen(marker_label);
        sb_metrics marker_metrics;
        sb_command *c;
        const char *copy;
        int offset, marker_x, marker_right;
        int64_t available_offset;
        if (measure(l, style->font_size, marker_label, &marker_metrics)) return -1;
        copy = sb_copy(&l->arena, marker_label, n);
        if (!copy) return -1;
        available_offset = (int64_t)gutter - marker_metrics.width - sb_scaled(l, 5);
        offset = available_offset > 0 ? (int)available_offset : 0;
        if (add(l, x - gutter, offset, &marker_x) ||
            add(l, marker_x, marker_metrics.width, &marker_right)) return -1;
        marker_index = l->count;
        c = sb_emit(l, SB_TEXT);
        if (!c) return -1;
        c->x = marker_x; c->y = inner_y;
        c->w = marker_metrics.width; c->h = marker_metrics.ascent + marker_metrics.descent;
        c->color = style->color; c->font_size = sb_scaled(l, style->font_size); c->node = node; c->text = copy;
    }
    clip_x = inner_x; clip_y = inner_y; clip_width = inner_width;
    if (style->clip_overflow) {
        if (add(l, box_x, border[3], &clip_x) || add(l, box_y, border[0], &clip_y) ||
            add(l, inner_width, padding_width, &clip_width)) return -1;
    }
    clip = l->count;
    if (emit_rect(l, SB_PUSH_CLIP, clip_x, clip_y, clip_width, 0, 0, node)) return -1;
    if (measure(l, style->font_size, "", &strut)) return -1;
    f.x = inner_x; f.width = inner_width; f.y = inner_y;
    {
        int64_t indent;
        if (style->text_indent_calc) {
            indent = snap_length(signed_length_exact(l, style->text_indent, inner_width), false);
        } else {
            int64_t numerator = (int64_t)style->text_indent *
                (style->text_indent_percent ? inner_width : (l->zoom ? l->zoom : 100));
            indent = numerator < 0 ? -((-numerator + 50) / 100) : (numerator + 50) / 100;
        }
        int64_t first_width = (int64_t)inner_width - indent;
        if (signed_coordinate(l, indent, &f.indent) || first_width > INT_MAX)
            return error(l, "text indent overflow");
        f.first_width = first_width > 0 ? (int)first_width : 0;
        f.first_line = true;
        /* Preserve the visible first-line overhang without changing the
         * existing clipping policy for other overflow. Ancestor clips and
         * the viewport still constrain the resulting rectangle. */
        if (f.indent < 0 && !style->clip_overflow) {
            int64_t left = (int64_t)inner_x + f.indent;
            if (left < 0) left = 0;
            int64_t expanded = (int64_t)clip_width + inner_x - left;
            if (expanded > INT_MAX) return error(l, "text indent clip overflow");
            l->commands[clip].x = (int)left;
            l->commands[clip].w = (int)expanded;
        }
    }
    /* A filling descendant shares both edges of its containing block.
     * A fixed size moves with the leading edge. Integer padding and borders
     * inset those edges without changing their fractional parts. */
    f.edges = forced.edges;
    if (parent && parent->layout == l && !doc->nodes[parent->block].style.grid &&
        !doc->nodes[parent->block].style.flex_row && style->display == SB_BLOCK &&
        style->position != SB_ABSOLUTE && !style->float_side && !replaced) {
        f.edges.left = f.edges.right = parent->edges.left;
        f.edges.top = f.edges.bottom = parent->edges.top;
        if ((!style->width && (int64_t)outer_width + ml + mr == width) ||
            (simple_percent(style->width) && size_exact(l, style->width, 1, false) == 10000 &&
             !style->min_width && !style->max_width))
            f.edges.right = parent->edges.right;
        if (simple_percent(style->height) && size_exact(l, style->height, 1, true) == 10000 &&
            height_basis >= 0 && !style->min_height && !style->max_height)
            f.edges.bottom = parent->edges.bottom;
    }
    l->commands[clip].edges = f.edges;
    if (fill != SIZE_MAX) l->commands[fill].edges = f.edges;
    if (border_first != SIZE_MAX) {
        sb_command *side = &l->commands[border_first];
        for (int j = 0; j < 4; ++j) side[j].edges = f.edges;
        side[0].edges.bottom = f.edges.top;
        side[1].edges.left = f.edges.right;
        side[2].edges.top = f.edges.bottom;
        side[3].edges.right = f.edges.left;
    }
    f.clip = clip;
    /* Keep the structural box for positioning and stacking even when
     * its children paint outside. Inline flow still clips by default. */
    /* The viewport bounds painting at the document root. A short body
     * containing floats must not clip their visible descendants. */
    bool document_box = !node || (!doc->nodes[node].parent && doc->nodes[node].tag &&
                                  !strcmp(doc->nodes[node].tag, "body"));
    const sb_style *outer = parent && doc->nodes[node].parent == parent->block ?
                            &doc->nodes[parent->block].style : NULL;
    bool inline_column_item = outer && outer->display == SB_INLINE_BLOCK &&
                              outer->flex_row && outer->flex_column;
    bool direct_layout_item = outer && (outer->flex_row || outer->grid) &&
                              style->position == SB_STATIC && !style->z_index_set;
    l->commands[clip].overflow_visible = !style->clip_overflow &&
        (document_box || style->visible_overflow || style->flex_row || style->grid ||
         style->display == SB_INLINE_BLOCK || inline_column_item || direct_layout_item);
    l->commands[clip].clip_inset = style->clip_overflow ? border[0] : border[0] + padding[0];
    if (add(l, box_x, border[3], &f.padding_x) || add(l, box_y, border[0], &f.padding_y) ||
        add(l, inner_width, padding_width, &f.padding_width)) return -1;
    if (line_extents(l, style, &strut, &f.strut_ascent, &f.strut_descent)) return -1;
    f.ascent = f.strut_ascent;
    f.descent = f.strut_descent;
    if (replaced) {
        if (emit_rect(l, SB_IMAGE, inner_x, inner_y, image_width, image_height, 0, node) ||
            add(l, inner_y, image_height, &f.y)) return -1;
    } else {
        if ((style->grid || style->flex_row) && resolve_gaps(&f, style)) return -1;
        int row = style->grid ? (grid_ready ? grid_children(&f, node, &plan) : 0) :
                  style->flex_row ? flex_children(&f, node) : 0;
        if (row < 0) return -1;
        item_layout = row != 0;
        if (item_layout && absolute_before(&f, 0)) return -1;
        if (!row && (children(&f, node) || flush_word(&f) || flush_line(&f, false, true))) return -1;
    }
    /* A positioned descendant can extend beyond an empty wrapper. Keep
     * explicit clips on the path even when it paints in a different scope. */
    if (!style->clip_overflow && initial_layers != l->layers)
        l->commands[clip].overflow_visible = true;
    if (marker_index != SIZE_MAX) {
        int minimum;
        if (add(l, f.strut_ascent, f.strut_descent, &minimum) ||
            add(l, inner_y, minimum, &minimum)) return -1;
        if (f.y < minimum) f.y = minimum;
        /* Align the marker with the first descendant line, including a block
         * such as <li><p> without creating an extra anonymous line. */
        for (i = clip + 1; i < l->count; ++i) {
            sb_command *item = &l->commands[i];
            if (item->op == SB_TEXT || item->op == SB_IMAGE || sb_control_op(item->op)) {
                sb_metrics fm, mm;
                int64_t baseline, top;
                if (measure(l, style->font_size, "", &mm)) return -1;
                if (item->op == SB_IMAGE || sb_control_op(item->op)) baseline = (int64_t)item->y + item->h;
                else {
                    if (measure_effective(l, item->font_size, "", &fm)) return -1;
                    baseline = (int64_t)item->y + fm.ascent;
                }
                top = baseline - mm.ascent;
                if (signed_coordinate(l, top, &l->commands[marker_index].y)) return -1;
                break;
            }
        }
    }
    /* Normal blocks share exclusions and do not grow to contain floats.
     * A formatting-context root includes them in its natural block size. */
    int float_end = 0;
    if (initial_floats != f.floats->count) {
        float_end = clear_y(f.floats, SB_FLOAT_BOTH, 0);
        if (!inherited && float_end > f.y) f.y = float_end;
    }
    int natural_height = f.y > inner_y ? f.y - inner_y : 0;
    content_height = natural_height;
    if (!replaced && resolve_content_height(&f, style, content_height, &content_height)) return -1;
    /* Constraining the block height does not clip overflowing line boxes. */
    if (!style->clip_overflow && natural_height > content_height)
        l->commands[clip].overflow_visible = true;
    {
        positioned *p;
        int containing_height;
        if (add(l, content_height, padding_height, &containing_height)) return -1;
        for (p = f.absolute; p; p = p->next) {
            const sb_style *ps = p->style;
            int top = 0, right = 0, bottom_offset = 0, left = 0;
            if (box_margins(l, ps, f.padding_width, margins)) return -1;
            int ml = margins[3], mr = margins[1], mt = margins[0], mb = margins[2];
            if (((ps->inset_mask & 1u) && scaled_inset(l, ps, 0, containing_height, &top)) ||
                ((ps->inset_mask & 2u) && scaled_inset(l, ps, 1, f.padding_width, &right)) ||
                ((ps->inset_mask & 4u) && scaled_inset(l, ps, 2, containing_height, &bottom_offset)) ||
                ((ps->inset_mask & 8u) && scaled_inset(l, ps, 3, f.padding_width, &left))) return -1;
            int64_t available = (int64_t)containing_height - top - bottom_offset - mt - mb;
            if (p->pending && layout_positioned(&f, p, containing_height, available)) return -1;
            int64_t dest_x = (int64_t)p->static_x + ml, dest_y = p->static_y;
            if (item_layout) {
                /* Auto grid lines on a positioned grid use its padding edges.
                 * Flex static positions use the content box, even after wrap. */
                bool grid_box = style->grid && style->position != SB_STATIC;
                int64_t sx = (int64_t)(grid_box ? f.padding_width : inner_width) - p->box.width - ml - mr;
                int64_t sy = (int64_t)(grid_box ? containing_height : content_height) - p->box.height - mt - mb;
                sb_item_align align = item_alignment(style, ps);
                dest_x = (int64_t)(grid_box ? f.padding_x : inner_x) + ml;
                dest_y = grid_box ? f.padding_y : inner_y;
                if (style->grid) {
                    sb_item_align justify = ps->justify_self == SB_ITEM_AUTO ? style->justify_items : ps->justify_self;
                    dest_x += static_align(justify, sx, false);
                    dest_y += static_align(align, sy, false);
                } else if (style->flex_column) {
                    dest_x += static_align(align, sx, style->wrap_reverse);
                    dest_y += static_main(style, sy);
                } else {
                    dest_x += static_main(style, sx);
                    dest_y += static_align(align, sy, style->wrap_reverse);
                }
            }
            if (ps->inset_mask & 8u) {
                dest_x = (int64_t)f.padding_x + left + ml;
                if (ps->inset_mask & 2u) {
                    int64_t spare = (int64_t)f.padding_width - left - right - p->box.width - ml - mr;
                    dest_x += inset_margin(l, ps, false, f.padding_width, left, right, spare);
                }
            } else if (ps->inset_mask & 2u)
                dest_x = (int64_t)f.padding_x + f.padding_width - right - mr - p->box.width;
            if (ps->inset_mask & 1u) {
                dest_y = (int64_t)f.padding_y + top + mt;
                if (ps->inset_mask & 4u)
                    dest_y += inset_margin(l, ps, true, containing_height, top, bottom_offset, available - p->box.height);
            } else if (ps->inset_mask & 4u)
                dest_y = (int64_t)f.padding_y + containing_height - bottom_offset - mb - p->box.height;
            else dest_y += mt;
            if (translate_commands(l, p->layer->first, p->layer->after,
                                   dest_x - p->box.x, dest_y - p->box.y)) return -1;
        }
    }
    if (add(l, inner_y, content_height, &end) || add(l, end, padding[2], &end) || add(l, end, border[2], &end)) return -1;
    if (style->clip_overflow) {
        if (add(l, content_height, padding_height, &l->commands[clip].h)) return -1;
    } else {
        l->commands[clip].h = content_height;
        if (float_end > inner_y && float_end - inner_y > content_height)
            l->commands[clip].h = float_end - inner_y;
    }
    if (fill != SIZE_MAX) {
        l->commands[fill].h = end - box_y;
        clip_background(&l->commands[fill], style, border,
                        inner_x, inner_y, inner_width, content_height);
    }
    if (finish_border(l, border_first, outer_width, end - box_y, border)) return -1;
    if (!sb_emit(l, SB_POP_CLIP) || signed_coordinate(l, (int64_t)end + mb + dy, bottom)) return -1;
    if ((dx || dy) && translate_commands(l, first, l->count, dx, dy)) return -1;
    int collapse_overflow = 0;
    if (!style->clip_overflow && f.collapse_overflow &&
        signed_coordinate(l, (int64_t)f.collapse_overflow + dy, &collapse_overflow)) return -1;
    if (geometry) *geometry = (block_geometry){.x = box_x + dx, .y = box_y + dy, .width = outer_width,
        .height = end - box_y, .natural_height = natural_height,
        .raw_height = f.raw_height, .top_positive = f.top_positive, .top_negative = f.top_negative,
        .collapse_overflow = collapse_overflow,
        .fill = fill, .clip = clip,
        .border_first = border_first};
    /* The first item can still move and stretch during packing. Track
     * its baseline relative to its clip, synthesizing at the border end
     * if it has no line box (Flexbox §8.5, Grid §11). */
    if (f.last_item_baseline && f.has_baseline) {
        if (signed_coordinate(l, (int64_t)f.last_baseline + dy, &parent->last_baseline)) return -1;
        parent->has_baseline = true;
    }
    if (f.first_item_baseline) {
        parent->item_clip = clip;
        parent->item_from_bottom = !f.has_baseline;
        int64_t baseline = f.has_baseline ? f.last_baseline : end;
        if (signed_coordinate(l, baseline + dy - l->commands[clip].y -
                              (f.has_baseline ? 0 : l->commands[clip].h), &parent->item_offset)) return -1;
    }
    /* CSS 2.2 §10.8.1 uses the last in-flow baseline unless clipped
     * or empty, in which case the bottom margin edge is the baseline. */
    if (geometry && style->display == SB_INLINE_BLOCK) {
        geometry->baseline = *bottom;
        if (item_layout && f.item_clip) {
            const sb_command *item = &l->commands[f.item_clip];
            if (signed_coordinate(l, (int64_t)item->y + f.item_offset +
                                  (f.item_from_bottom ? item->h : 0), &geometry->baseline)) return -1;
        } else if (!style->clip_overflow && f.has_baseline &&
            signed_coordinate(l, (int64_t)f.last_baseline + dy, &geometry->baseline)) return -1;
    }
    return 0;
}
/* Build selectable text from the DOM rather than visual lines. Soft wrapping
 * never changes this stream; only structural and explicit breaks add newlines. */
typedef struct {
    sb_layout *layout;
    const sb_document *doc;
    char *bytes;
    size_t length, capacity;
    size_t *heads;
    /* Collapsing retains the first space's visibility even if a later
     * whitespace node has a different style. */
    enum { NO_SPACE, VISIBLE_SPACE, HIDDEN_SPACE } space;
    bool block_break, inline_item;
} text_builder;
static int text_reserve(text_builder *b, size_t extra) {
    size_t needed, capacity;
    char *next;
    if (extra > SIZE_MAX - b->length - 1) return error(b->layout, "plain text too large");
    needed = b->length + extra + 1;
    if (needed <= b->capacity) return 0;
    capacity = b->capacity ? b->capacity : 256;
    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2) { capacity = needed; break; }
        capacity *= 2;
    }
    next = sb_alloc(&b->layout->arena, capacity);
    if (!next) return -1;
    if (b->length) memcpy(next, b->bytes, b->length);
    b->bytes = next; b->capacity = capacity; b->bytes[b->length] = 0;
    return 0;
}
static int text_append(text_builder *b, const char *s, size_t n) {
    if (text_reserve(b, n)) return -1;
    memcpy(b->bytes + b->length, s, n);
    b->length += n; b->bytes[b->length] = 0;
    return 0;
}
static int text_begin(text_builder *b) {
    if (b->block_break) {
        if (b->length && b->bytes[b->length - 1] != '\n' && text_append(b, "\n", 1)) return -1;
    }
    b->block_break = false;
    return 0;
}
static int logical_item(text_builder *b, bool invisible) {
    /* A hidden word can separate two visible spaces without consuming
     * a deferred block break at the end of selectable text. */
    bool space = b->space == VISIBLE_SPACE && b->inline_item;
    if ((!invisible || space) && text_begin(b)) return -1;
    if (space && text_append(b, " ", 1)) return -1;
    b->space = NO_SPACE;
    b->inline_item = true;
    return 0;
}
static int logical_text(text_builder *b, const char *s, const sb_style *style) {
    if (style->pre) {
        if (!*s) return 0;
        if (logical_item(b, style->invisible)) return -1;
        if (style->invisible) {
            b->inline_item = s[strlen(s) - 1] != '\n';
            return 0;
        }
        while (*s) {
            const char *start = s;
            if (*s == '\t') {
                if (text_append(b, "        ", 8)) return -1;
                ++s;
            } else {
                while (*s && *s != '\t') ++s;
                if (text_append(b, start, (size_t)(s - start))) return -1;
            }
        }
        b->inline_item = b->length && b->bytes[b->length - 1] != '\n';
        return 0;
    }
    while (*s) {
        if (style->pre_line && *s == '\n') {
            if (!style->invisible && (text_begin(b) || text_append(b, "\n", 1))) return -1;
            b->space = NO_SPACE; b->inline_item = false;
            ++s;
        } else if (whitespace((unsigned char)*s)) {
            if (!b->space) b->space = style->invisible ? HIDDEN_SPACE : VISIBLE_SPACE;
            do { ++s; } while (whitespace((unsigned char)*s) && !(style->pre_line && *s == '\n'));
        } else {
            const char *start = s;
            if (logical_item(b, style->invisible)) return -1;
            while (*s && !whitespace((unsigned char)*s)) ++s;
            if (!style->invisible && text_append(b, start, (size_t)(s - start))) return -1;
        }
    }
    return 0;
}
static void logical_block(text_builder *b, const sb_style *style) {
    if (!style->invisible) b->block_break = true;
    b->space = NO_SPACE;
    b->inline_item = false;
}
static int logical_children(text_builder *b, size_t node) {
    size_t i;
    for (i = b->doc->nodes[node].first; i; i = b->doc->nodes[i].next) {
        const sb_node *n = &b->doc->nodes[i];
        bool block;
        if (n->style.display == SB_NONE) continue;
        if (b->heads) {
            for (size_t run = b->heads[i]; run; run = b->layout->commands[run - 1].text_offset)
                b->layout->text_order[b->layout->text_count++] = run - 1;
        }
        if (!n->tag) {
            if (logical_text(b, n->text, &n->style)) return -1;
            continue;
        }
        if (!strcmp(n->tag, "br")) {
            if (!n->style.invisible && (text_begin(b) || text_append(b, "\n", 1))) return -1;
            b->space = NO_SPACE; b->inline_item = false;
            continue;
        }
        block = n->style.display == SB_BLOCK;
        if (block) logical_block(b, &n->style);
        bool atomic = sb_control_node(n) || n->style.display == SB_INLINE_BLOCK;
        if (atomic || !strcmp(n->tag, "img")) {
            if (atomic || (n->pixels && n->image_width > 0 && n->image_height > 0)) {
                if (logical_item(b, n->style.invisible)) return -1;
                if (n->style.display == SB_INLINE_BLOCK && n->first) {
                    b->inline_item = false;
                    if (logical_children(b, i)) return -1;
                    b->space = NO_SPACE; b->inline_item = true;
                }
            } else if (n->alt && logical_text(b, n->alt, &n->style)) return -1;
        } else if (logical_children(b, i)) return -1;
        if (block) logical_block(b, &n->style);
    }
    return 0;
}
static int index_text(sb_layout *layout, const sb_document *doc) {
    text_builder b = {0};
    size_t i, cursor = 0;
    b.layout = layout; b.doc = doc;
    sb_arena scratch = {.view = layout->arena.view};
    if (layout->reordered) {
        /* Bucket runs by source node. Before assigning byte offsets the
         * offset field links runs within a node in their original order. */
        size_t runs = 0;
        for (i = 0; i < layout->count; ++i) runs += layout->commands[i].op == SB_TEXT;
        if (runs) {
            if (runs > SIZE_MAX / sizeof(size_t) || doc->count > SIZE_MAX / sizeof(size_t))
                return error(layout, "text order too large");
            layout->text_order = sb_alloc(&layout->arena, runs * sizeof(size_t));
            if (!layout->text_order) return -1;
            b.heads = sb_alloc(&scratch, doc->count * sizeof(size_t));
            if (!b.heads) return -1;
            for (i = layout->count; i; --i) {
                sb_command *c = &layout->commands[i - 1];
                c->text_offset = SIZE_MAX;
                if (c->op != SB_TEXT) continue;
                c->text_offset = b.heads[c->node];
                b.heads[c->node] = i;
            }
        }
    }
    int failed = doc->nodes[0].style.display != SB_NONE && logical_children(&b, 0);
    sb_release(&scratch);
    if (failed || text_reserve(&b, 0)) return -1;
    layout->plain_text = b.bytes; layout->text_length = b.length;
    for (i = 0; i < sb_text_limit(layout); ++i) {
        sb_command *c = sb_text_at(layout, i);
        size_t len;
        c->text_offset = SIZE_MAX;
        if (c->op != SB_TEXT || !c->text ||
            (doc->nodes[c->node].tag && !strcmp(doc->nodes[c->node].tag, "li"))) continue;
        len = strlen(c->text);
        while (cursor <= b.length && (len > b.length - cursor ||
               memcmp(b.bytes + cursor, c->text, len))) {
            if (cursor == b.length || (b.bytes[cursor] != ' ' && b.bytes[cursor] != '\n'))
                return error(layout, "logical text does not match layout");
            ++cursor;
        }
        if (cursor > b.length || len > b.length - cursor ||
            memcmp(b.bytes + cursor, c->text, len))
            return error(layout, "logical text does not match layout");
        c->text_offset = cursor;
        cursor += len;
    }
    return 0;
}
int sb_build_layout(sb_layout *layout, const sb_document *doc) {
    int bottom = 0;
    block_geometry root = {0};
    if (!layout || !doc || !doc->count || layout->width <= 0 || !layout->arena.view ||
        !layout->arena.view->measure) return layout && layout->arena.view ?
            error(layout, "invalid layout arguments") : -1;
    if (doc->nodes[0].style.display != SB_NONE &&
        block(layout, doc, 0, 0, layout->width, 0, &bottom, NULL, 0, layout->width, -1, block_dimensions(-1, -1), &root, NULL, NULL)) return -1;
    layout->height = bottom > 0 ? bottom : 0;
    if (root.collapse_overflow > layout->height) layout->height = root.collapse_overflow;
    /* Hidden boxes still participate in baseline alignment, line breaks and
     * positioning. Keep clip pairs and layer indices intact for descendants
     * that restore visibility. Inert markers retain fragment destinations. */
    for (size_t i = 0; i < layout->count; ++i) {
        sb_command *c = &layout->commands[i];
        if (c->op != SB_PUSH_CLIP && c->op != SB_POP_CLIP && doc->nodes[c->node].style.invisible)
            *c = (sb_command){.op = SB_MARKER, .node = c->node, .x = c->x, .y = c->y};
    }
    return index_text(layout, doc);
}
