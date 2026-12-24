#include "core/internal.h"
#include "core/clip.h"
#include "srvrui/atlas.h"
#include "srvrui/provider.h"
#include "srvrui/paint_internal.h"
#include <srvr_browser/srvrui.h>
#include <math.h>

static sb_metrics measure(void *context, int size, const char *text) {
    const sb_fallback *provider = context;
    if (provider && !sb_atlas_covers(size, text)) return provider->measure(size, text);
    return sb_atlas_measure(size, text);
}

sb_view *sb_srvrui_create(const sb_limits *limits) {
    sb_view *view = sb_view_create(measure, NULL, limits);
    if (view) view->x_height = sb_atlas_x_height;
    return view;
}

sb_view *sb_srvrui_with_fallback(const sb_limits *limits, sb_fallback *provider) {
    sb_view *view = sb_view_create(measure, provider, limits);
    if (view) {
        view->x_height = sb_atlas_x_height;
        view->run_advance = provider->advance;
        view->run_caret = provider->caret;
        view->boundaries = provider->boundaries;
    }
    return view;
}

static int draw_run(struct desk_canvas *canvas, const sb_fallback *provider,
                    const sb_command *cmd, struct desk_rect r, uint32_t color) {
    if (provider) {
        if (provider->draw(canvas, cmd->font_size, r.x, r.y, cmd->text, color)) return -1;
    } else {
        sb_atlas_draw(canvas, cmd->font_size, r.x, r.y, cmd->text, color);
    }
    return 0;
}

/* Inverse mapping from logical pixel centers to source samples. Apply the
 * position to the difference between fitted and available lengths. Split
 * the product before multiplying by a percentage to stay within int64_t. */
typedef struct {
    int64_t bias, span, step, divisor;
    bool empty;
} sample_map;

static sample_map map_axis(int box, int source, int numerator, int denominator, int position, int zoom) {
    int pixels = 0;
    if (sb_object_is_length(position)) {
        pixels = sb_object_length_pixels(position);
        position = sb_object_length_far(position) ? 5000 : -5000;
    } else if (sb_object_is_calc(position)) sb_object_calc_parts(position, &position, &pixels);
    int64_t span = (int64_t)source * numerator;
    int64_t extra = span - (int64_t)box * denominator;
    int percentage = 5000 + position;
    int64_t quotient = extra / 5000;
    int64_t tail = (extra % 5000) * percentage - (int64_t)pixels * zoom * denominator;
    /* Fold the fixed offset into the quotient before multiplying. This
     * preserves cancellation near int64 limits for mixed percentages. */
    int64_t remainder = (tail - (tail < 0 ? 4999 : 0)) / 5000;
    if (percentage) {
        int64_t shift = remainder / percentage;
        quotient += shift;
        remainder -= shift * percentage;
        if (quotient && remainder) {
            int product_sign = (quotient < 0) == (percentage < 0) ? 1 : -1;
            if ((remainder < 0) != (product_sign < 0)) {
                quotient -= percentage < 0 ? -product_sign : product_sign;
                remainder += product_sign * (percentage < 0 ? -(int64_t)percentage : percentage);
            }
        }
    }
    int64_t absolute_q = quotient < 0 ? -quotient : quotient;
    int64_t absolute_p = percentage < 0 ? -(int64_t)percentage : percentage;
    if (absolute_p && absolute_q > INT64_MAX / absolute_p)
        return (sample_map){.empty = true};
    int64_t bias = quotient * percentage;
    /* Coordinates are doubled so the first sample falls at 0.5px.
     * Round toward -infinity even when the image is smaller than the box. */
    if ((remainder > 0 && bias > INT64_MAX - remainder) ||
        (remainder < 0 && bias < INT64_MIN - remainder)) return (sample_map){.empty = true};
    bias += remainder;
    if (bias > INT64_MAX - denominator) return (sample_map){.empty = true};
    return (sample_map){bias + denominator, 2 * span, 2LL * denominator, 2LL * numerator, false};
}

static int sample_axis(sample_map map, int offset) {
    if (map.empty) return -1;
    int64_t delta = offset * map.step;
    if (map.bias > INT64_MAX - delta) return -1;
    int64_t point = delta + map.bias;
    if (point < 0 || point >= map.span) return -1;
    return (int)(point / map.divisor);
}

static void draw_image(struct desk_canvas *canvas, const sb_node *node, struct desk_rect box,
                       struct desk_rect visible, bool focused, int zoom) {
    int w = node->image_width, h = node->image_height;
    if (!node->pixels || w <= 0 || h <= 0 || !visible.w || !visible.h) return;
    int nx = box.w, dx = w, ny = box.h, dy = h;
    sb_fit fit = node->style.object_fit;
    if (!zoom) zoom = 100;
    if (fit == SB_FIT_SCALE_DOWN)
        fit = (int64_t)w * zoom > (int64_t)box.w * 100 || (int64_t)h * zoom > (int64_t)box.h * 100
            ? SB_FIT_CONTAIN : SB_FIT_NONE;
    if (fit == SB_FIT_NONE) {
        nx = ny = zoom;
        dx = dy = 100;
    } else if (fit != SB_FIT_FILL) {
        bool width_smaller = (int64_t)box.w * h < (int64_t)box.h * w;
        if (width_smaller == (fit == SB_FIT_CONTAIN)) {
            ny = nx;
            dy = dx;
        } else {
            nx = ny;
            dx = dy;
        }
    }
    sample_map mx = map_axis(box.w, w, nx, dx, node->style.object_x, zoom);
    sample_map my = map_axis(box.h, h, ny, dy, node->style.object_y, zoom);
    int x0 = visible.x - box.x, y0 = visible.y - box.y;
    for (int row = 0; row < visible.h; row++) {
        int y = y0 + row, sy = sample_axis(my, y);
        uint32_t last = 0;
        int run = 0;
        for (int col = 0; col < visible.w; col++) {
            int x = x0 + col;
            int sx = sample_axis(mx, x);
            uint32_t color;
            if (focused && (!x || !y || x == box.w - 1 || y == box.h - 1))
                color = 0x102a43;
            else if (sx >= 0 && sy >= 0)
                color = node->pixels[(size_t)sy * w + sx];
            else {
                /* Leave the element's background visible outside a contained image. */
                if (run) desk_fill(canvas, (struct desk_rect){visible.x + col - run,
                                    visible.y + row, run, 1}, last);
                run = 0;
                continue;
            }
            if (run && color != last) {
                desk_fill(canvas, (struct desk_rect){visible.x + col - run,
                          visible.y + row, run, 1}, last);
                run = 0;
            }
            last = color;
            ++run;
        }
        if (run) desk_fill(canvas, (struct desk_rect){visible.x + visible.w - run,
                           visible.y + row, run, 1}, last);
    }
}

/* Draw inside the control's own box so the clip applies at every density.
 * Keyboard focus uses a dark outer stroke and a gold inner stroke. */
static void draw_checkbox(struct desk_canvas *canvas, const sb_node *node,
                          struct desk_rect box, bool focused) {
    int side = box.w, inset = 0, border, stroke, inner, x, y, i, mark_min, mark_max;
    uint32_t frame = node->disabled ? 0x8897a6 : node->checked ? 0x164b8f : 0x475569;
    uint32_t fill = node->disabled ? 0xe2e8f0 : node->checked ? 0x205ca8 : 0xffffff;
    uint32_t check = node->disabled ? 0x64748b : 0xffffff;
    if (side <= 0 || box.h != side) return;
    border = (side + 17) / 18;
    if (focused && !node->disabled) {
        desk_fill(canvas, box, 0x102a43);
        inset = border;
        inner = side - inset * 2;
        if (inner <= 0) return;
        desk_fill(canvas, (struct desk_rect){box.x + inset, box.y + inset, inner, inner}, 0xffdc77);
        inset += border;
        inner = side - inset * 2;
        if (inner <= 0) return;
        desk_fill(canvas, (struct desk_rect){box.x + inset, box.y + inset, inner, inner}, fill);
        mark_min = inset; mark_max = side - inset;
    } else {
        inner = side;
        x = box.x; y = box.y;
        desk_fill(canvas, (struct desk_rect){x, y, inner, inner}, frame);
        if (inner <= border * 2) return;
        desk_fill(canvas, (struct desk_rect){x + border, y + border,
                  inner - border * 2, inner - border * 2}, fill);
        mark_min = border; mark_max = side - border;
    }
    if (!node->checked) return;
    /* Two diagonals, with a longer upstroke and a 2px stroke at 100%. */
    stroke = (side + 8) / 9;
    if (stroke > mark_max - mark_min) stroke = mark_max - mark_min;
    if (stroke <= 0) return;
    for (i = 0; i <= 10; ++i) {
        int px = (int)((int64_t)(4 + i) * side / 18);
        int py = (int)((int64_t)(i <= 4 ? 9 + i : 13 - (i - 4) * 3 / 2) * side / 18);
        if (px < mark_min) px = mark_min;
        if (py < mark_min) py = mark_min;
        if (px > mark_max - stroke) px = mark_max - stroke;
        if (py > mark_max - stroke) py = mark_max - stroke;
        desk_fill(canvas, (struct desk_rect){box.x + px, box.y + py, stroke, stroke}, check);
    }
}

/* Shared framing for single-line controls. */
static void draw_control_frame(const sb_view *v, struct desk_canvas *canvas,
                               const sb_node *node, size_t index, struct desk_rect box,
                               uint32_t fill, uint32_t border) {
    bool focused = v->focused == index && !node->disabled;
    int ring = sb_scaled(&v->layout, 1);
    if (ring < 1) ring = 1;
    desk_fill(canvas, box, focused ? 0x102a43 : border);
    if (focused && box.w > ring * 2 && box.h > ring * 2) {
        desk_fill(canvas, (struct desk_rect){box.x + ring, box.y + ring,
                  box.w - ring * 2, box.h - ring * 2}, 0xffdc77);
        ring += ring;
    }
    if (box.w > ring * 2 && box.h > ring * 2)
        desk_fill(canvas, (struct desk_rect){box.x + ring, box.y + ring,
                  box.w - ring * 2, box.h - ring * 2}, fill);
}

/* Text fields keep their value and selection outside the document text tape.
 * The shared geometry supplies the same horizontal scroll used by hit tests. */
static int draw_field(const sb_view *v, struct desk_canvas *canvas, const sb_command *cmd,
                      struct desk_rect box, struct desk_rect frame, int scroll_y) {
    const sb_node *node = &v->doc.nodes[cmd->node];
    const sb_fallback *provider;
    bool focused = v->focused == cmd->node && !node->disabled;
    const sb_field *field = focused && v->composing ? &v->preview : node->field;
    int unit = sb_scaled(&v->layout, 1), pad_x = sb_scaled(&v->layout, 6);
    int pad_y = sb_scaled(&v->layout, 2), anchor_x, focus_x;
    int64_t run_x, run_y, ax, fx;
    sb_command run;
    struct desk_rect saved, inner, r;
    int result = 0;
    if (!field || box.w <= 0 || box.h <= 0) return 0;
    if (unit < 1) unit = 1;
    draw_control_frame(v, canvas, node, cmd->node, box,
                       node->disabled ? 0xe2e8f0 : 0xffffff,
                       node->disabled ? 0x8897a6 : 0x475569);
    if ((int64_t)pad_x * 2 >= box.w || (int64_t)pad_y * 2 >= box.h) return 0;
    if (sb_field_geometry(v, cmd, &run, &anchor_x, &focus_x)) return -1;
    run_x = (int64_t)frame.x + run.x;
    run_y = (int64_t)frame.y + run.y - scroll_y;
    ax = (int64_t)frame.x + anchor_x; fx = (int64_t)frame.x + focus_x;
    if (run_x < INT32_MIN || run_x > INT32_MAX || run_y < INT32_MIN || run_y > INT32_MAX)
        return 0;
    r = (struct desk_rect){(int)run_x, (int)run_y, run.w, run.h};
    inner = (struct desk_rect){box.x + pad_x, box.y + pad_y,
                               box.w - pad_x * 2, box.h - pad_y * 2};
    saved = canvas->clip;
    desk_clip(canvas, desk_intersect(saved, inner));
    provider = v->measure == measure ? v->context : NULL;
    if (provider && sb_atlas_covers(run.font_size, run.text)) provider = NULL;
    result = draw_run(canvas, provider, &run, r, node->disabled ? 0x64748b : 0x102a43);
    if (!result && focused && field->anchor != field->focus) {
        int64_t lo = ax < fx ? ax : fx, hi = ax < fx ? fx : ax;
        int64_t lo_clip = inner.x, hi_clip = (int64_t)inner.x + inner.w;
        if (lo < lo_clip) lo = lo_clip;
        if (hi > hi_clip) hi = hi_clip;
        if (hi > lo && lo >= INT32_MIN && lo <= INT32_MAX && hi - lo <= INT32_MAX) {
            struct desk_rect selection = {(int)lo, r.y, (int)(hi - lo), r.h};
            struct desk_rect old_clip = canvas->clip;
            desk_fill(canvas, selection, 0x205ca8);
            desk_clip(canvas, desk_intersect(old_clip, selection));
            result = draw_run(canvas, provider, &run, r, 0xffffff);
            canvas->clip = old_clip;
        }
    } else if (!result && focused && field->anchor == field->focus &&
               fx >= INT32_MIN && fx <= INT32_MAX) {
        desk_fill(canvas, (struct desk_rect){(int)fx, r.y, unit, r.h}, 0x102a43);
    }
    if (!result && focused && v->composing) {
        const sb_field *committed = node->field;
        size_t start = committed->anchor < committed->focus ? committed->anchor : committed->focus;
        size_t end = v->preview.focus;
        if (start <= end && end <= strlen(run.text)) {
            int first = sb_text_advance(v, &run, start), last = sb_text_advance(v, &run, end);
            if (first >= 0 && last > first) {
                int64_t lo = run_x + first, hi = run_x + last;
                int64_t clip_left = inner.x, clip_right = (int64_t)inner.x + inner.w;
                int thickness = unit < inner.h ? unit : inner.h;
                if (lo < clip_left) lo = clip_left;
                if (hi > clip_right) hi = clip_right;
                if (hi > lo && lo >= INT32_MIN && lo <= INT32_MAX && hi - lo <= INT32_MAX)
                    desk_fill(canvas, (struct desk_rect){(int)lo, inner.y + inner.h - thickness,
                              (int)(hi - lo), thickness}, 0x205ca8);
            }
        }
    }
    canvas->clip = saved;
    return result;
}

/* A select is a single clipped label and chevron; opening a native popup is
 * the host's responsibility. No option text enters the document tape. */
static int draw_choice(const sb_view *v, struct desk_canvas *canvas, const sb_command *cmd,
                       struct desk_rect box) {
    const sb_node *node = &v->doc.nodes[cmd->node];
    const sb_choice *choice = node->choice;
    const sb_fallback *provider;
    const char *label = "";
    char display[516];
    int pad_x = sb_scaled(&v->layout, 6), pad_y = sb_scaled(&v->layout, 2);
    int arrow_w = sb_scaled(&v->layout, 10), arrow_h = sb_scaled(&v->layout, 5);
    int arrow_area = sb_scaled(&v->layout, 20), stroke = sb_scaled(&v->layout, 2);
    int text_width, i, y;
    int64_t line_height;
    sb_metrics metrics;
    sb_command run = {0};
    struct desk_rect saved, inner;
    uint32_t ink = node->disabled ? 0x64748b : 0x102a43;
    if (!choice || box.w <= 0 || box.h <= 0) return 0;
    draw_control_frame(v, canvas, node, cmd->node, box,
                       node->disabled ? 0xe2e8f0 : 0xffffff,
                       node->disabled ? 0x8897a6 : 0x475569);
    if (choice->selected < choice->count && choice->options[choice->selected].label)
        label = choice->options[choice->selected].label;
    if (stroke < 1) stroke = 1;
    if ((int64_t)pad_x * 2 >= box.w || (int64_t)pad_y * 2 >= box.h) return 0;
    saved = canvas->clip;
    inner = (struct desk_rect){box.x + pad_x, box.y + pad_y,
                               box.w - pad_x * 2, box.h - pad_y * 2};
    desk_clip(canvas, desk_intersect(saved, inner));
    text_width = box.w - pad_x - arrow_area;
    if (text_width > 0 && *label) {
        if (sb_ellipsize(label, display, sizeof display, cmd->font_size, text_width,
                         v->measure, v->context, v->boundaries)) {
            canvas->clip = saved;
            return -1;
        }
        label = display;
        metrics = v->measure(v->context, cmd->font_size, label);
        line_height = (int64_t)metrics.ascent + metrics.descent;
        if (metrics.width < 0 || metrics.ascent < 0 || metrics.descent < 0 || line_height > INT32_MAX) {
            canvas->clip = saved;
            return -1;
        }
        struct desk_rect label_clip = {box.x + pad_x, inner.y, text_width, inner.h};
        struct desk_rect old_clip = canvas->clip;
        struct desk_rect r = {box.x + pad_x, box.y + (box.h - (int)line_height) / 2,
                              metrics.width, (int)line_height};
        run.op = SB_TEXT; run.node = cmd->node; run.text = label;
        run.font_size = cmd->font_size; run.w = metrics.width; run.h = (int)line_height;
        desk_clip(canvas, desk_intersect(old_clip, label_clip));
        provider = v->measure == measure ? v->context : NULL;
        if (provider && sb_atlas_covers(run.font_size, run.text)) provider = NULL;
        int result = draw_run(canvas, provider, &run, r, ink);
        canvas->clip = old_clip;
        if (result) { canvas->clip = saved; return -1; }
    }
    if (arrow_w > 1 && arrow_h > 0 && (int64_t)arrow_w + stroke - 1 <= inner.w &&
        (int64_t)arrow_h + stroke <= inner.h) {
        int x = box.x + box.w - pad_x - arrow_w - stroke + 1;
        int mid = (arrow_w - 1) / 2;
        y = box.y + (box.h - arrow_h - stroke) / 2;
        for (i = 0; i < arrow_w; ++i) {
            int step = i < arrow_w - 1 - i ? i : arrow_w - 1 - i;
            int down = mid ? (int)((int64_t)step * arrow_h / mid) : 0;
            desk_fill(canvas, (struct desk_rect){x + i, y + down, stroke, stroke}, ink);
        }
    }
    canvas->clip = saved;
    return 0;
}

/* The caption is bounded and centered within the control's own clip. */
static int draw_button(const sb_view *v, struct desk_canvas *canvas, const sb_command *cmd,
                       struct desk_rect box) {
    const sb_node *node = &v->doc.nodes[cmd->node];
    const sb_fallback *provider;
    bool pressed = v->pressed_button == cmd->node && !node->disabled;
    uint32_t fill = node->disabled ? 0xcbd5d5 : pressed ? 0x103f41 : 0x18575a;
    uint32_t ink = node->disabled ? 0x536667 : 0xffffff;
    int pad_x = sb_scaled(&v->layout, 12), pad_y = sb_scaled(&v->layout, 2);
    int width;
    char label[516];
    sb_metrics m;
    sb_command run = {0};
    struct desk_rect saved, inner, r;
    int result;
    if (!node->button || box.w <= 0 || box.h <= 0) return 0;
    draw_control_frame(v, canvas, node, cmd->node, box, fill,
                       node->disabled ? 0x8897a6 : 0x103f41);
    if ((int64_t)pad_x * 2 >= box.w || (int64_t)pad_y * 2 >= box.h) return 0;
    width = box.w - pad_x * 2;
    if (sb_ellipsize(node->button, label, sizeof label, cmd->font_size, width,
                     v->measure, v->context, v->boundaries)) return -1;
    if (!*label) return 0;
    m = v->measure(v->context, cmd->font_size, label);
    if (m.width < 0 || m.ascent < 0 || m.descent < 0 ||
        (int64_t)m.ascent + m.descent > INT32_MAX) return -1;
    run.op = SB_TEXT; run.node = cmd->node; run.text = label;
    run.font_size = cmd->font_size; run.w = m.width; run.h = m.ascent + m.descent;
    r = (struct desk_rect){box.x + (box.w - run.w) / 2,
                           box.y + (box.h - run.h) / 2, run.w, run.h};
    inner = (struct desk_rect){box.x + pad_x, box.y + pad_y, width, box.h - pad_y * 2};
    saved = canvas->clip;
    desk_clip(canvas, desk_intersect(saved, inner));
    provider = v->measure == measure ? v->context : NULL;
    if (provider && sb_atlas_covers(run.font_size, run.text)) provider = NULL;
    result = draw_run(canvas, provider, &run, r, ink);
    canvas->clip = saved;
    return result;
}

static bool document_point(const sb_view *v, struct desk_rect frame, int scroll_y,
                           int x, int y, int *doc_x, int *doc_y) {
    int64_t dx = (int64_t)x - frame.x, dy = (int64_t)y - frame.y;
    if (!v || frame.w != v->layout.width || scroll_y < 0 || dx < 0 || dy < 0 || dx >= frame.w ||
        dy >= frame.h || dy + scroll_y > INT32_MAX) return false;
    *doc_x = (int)dx; *doc_y = (int)(dy + scroll_y);
    return true;
}
size_t sb_srvrui_link_at(const sb_view *v, struct desk_rect frame, int scroll_y, int x, int y) {
    int doc_x, doc_y;
    return document_point(v, frame, scroll_y, x, y, &doc_x, &doc_y)
        ? sb_view_link_at(v, doc_x, doc_y) : 0;
}
size_t sb_srvrui_target_at(const sb_view *v, struct desk_rect frame, int scroll_y, int x, int y) {
    int doc_x, doc_y;
    return document_point(v, frame, scroll_y, x, y, &doc_x, &doc_y)
        ? sb_view_target_at(v, doc_x, doc_y) : 0;
}

static uint64_t paint_area(struct desk_rect rect) {
    return rect.w > 0 && rect.h > 0 ? (uint64_t)rect.w * (uint64_t)rect.h : 0;
}
static int paint_charge(sb_paint_budget *budget, uint64_t amount) {
    if (amount > budget->remaining) return -1;
    budget->remaining -= amount;
    if (!budget->until_poll || budget->until_poll > SB_PAINT_POLL)
        budget->until_poll = SB_PAINT_POLL;
    if (!budget->cancelled) {
        if (amount >= budget->until_poll) {
            amount = (amount - budget->until_poll) % SB_PAINT_POLL;
            budget->until_poll = SB_PAINT_POLL;
        }
        budget->until_poll -= amount;
        return 0;
    }
    while (amount >= budget->until_poll) {
        amount -= budget->until_poll;
        budget->until_poll = SB_PAINT_POLL;
        if (budget->cancelled(budget->context)) return -1;
    }
    budget->until_poll -= amount;
    return 0;
}
static bool paint_draw_op(sb_op op) {
    return op == SB_TEXT || op == SB_IMAGE || sb_control_op(op);
}

/* Source-over on SrvrUI's opaque RGB surface. Round once per channel. */
static uint32_t composite(uint32_t src, uint32_t dst, unsigned transparency) {
    unsigned alpha = 255 - transparency;
    uint32_t rgb = 0;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        unsigned s = (src >> shift) & 255, d = (dst >> shift) & 255;
        rgb |= ((s * alpha + d * transparency + 127) / 255) << shift;
    }
    return rgb;
}

/* Compositing each stop against the same opaque pixel first is linear
 * in premultiplied sRGB, including when the backdrop varies across a row. */
static uint32_t gradient_stop(uint32_t color, uint32_t backdrop) {
    return color >> 24 ? composite(color, backdrop, color >> 24) : color;
}

/* Axial ramps use hundredths of a physical pixel.
 * Oblique ramps keep two more digits for fractional projections. */
static uint32_t gradient_average(const sb_gradient *g, const int64_t *stops, const double *powers,
                                 int64_t cycle, uint32_t backdrop) {
    uint32_t result = 0;
    if (g->hints) {
        /* The mean of x^p over a segment is 1/(p+1). A zero-length
         * cycle averages adjacent colors without weighting by position. */
        double totals[3] = {0}, length = 0;
        int left = 0;
        for (int i = 1; i < g->count; ++i) {
            if (g->hints & (1u << i)) continue;
            double weight = cycle ? (double)(stops[i] - stops[left]) : 1;
            double blend = cycle ? 1 / (1 + powers[i]) : 0.5;
            uint32_t a = gradient_stop(g->colors[left], backdrop);
            uint32_t b = gradient_stop(g->colors[i], backdrop);
            for (int j = 0; j < 3; ++j) {
                int from = (a >> (j * 8)) & 255, to = (b >> (j * 8)) & 255;
                totals[j] += weight * (from + blend * (to - from));
            }
            length += weight;
            left = i;
        }
        for (int j = 0; j < 3; ++j)
            result |= (uint32_t)llround(totals[j] / length) << (j * 8);
        return result;
    }
    int64_t denominator = cycle ? 2 * cycle : 2 * (g->count - 1);
    for (int shift = 0; shift < 24; shift += 8) {
        int64_t sum = 0;
        for (int i = 1; i < g->count; ++i) {
            int64_t weight = cycle ? stops[i] - stops[i - 1] : 1;
            uint32_t a = gradient_stop(g->colors[i - 1], backdrop);
            uint32_t b = gradient_stop(g->colors[i], backdrop);
            sum += weight * (((a >> shift) & 255) + ((b >> shift) & 255));
        }
        result |= (uint32_t)((sum + denominator / 2) / denominator) << shift;
    }
    return result;
}
static uint32_t gradient_color(const sb_gradient *g, const int64_t *stops, const double *powers,
                               int64_t t, uint32_t backdrop) {
    if (g->count == 1) return gradient_stop(g->colors[0], backdrop);
    if (g->repeating) {
        int64_t cycle = stops[g->count - 1] - stops[0];
        if (g->conic) {
            if (!cycle) return gradient_stop(g->colors[g->count - 1], backdrop);
        } else if (cycle < (g->angle || g->radial ? 10000 : 100))
            return gradient_average(g, stops, powers, cycle, backdrop);
        int64_t offset = (t - stops[0]) % cycle;
        if (offset < 0) offset += cycle;
        t = stops[0] + offset;
    }
    if (t < stops[0]) return gradient_stop(g->colors[0], backdrop);
    for (int i = 1; i < g->count; ++i) {
        if (t >= stops[i] || (g->hints & (1u << i))) continue;
        int left = i - ((g->hints & (1u << (i - 1))) ? 2 : 1);
        int64_t span = stops[i] - stops[left], at = t - stops[left];
        uint32_t a = gradient_stop(g->colors[left], backdrop);
        uint32_t b = gradient_stop(g->colors[i], backdrop), rgb = 0;
        if (a == b) return a;
        if (left + 1 != i && powers[i] != 1) {
            if (!powers[i]) return b;
            if (isinf(powers[i])) return a;
            double blend = pow((double)at / span, powers[i]);
            for (int shift = 0; shift < 24; shift += 8) {
                int from = (a >> shift) & 255, to = (b >> shift) & 255;
                rgb |= (uint32_t)llround(from + blend * (to - from)) << shift;
            }
            return rgb;
        }
        for (int shift = 0; shift < 24; shift += 8) {
            int64_t from = (a >> shift) & 255, to = (b >> shift) & 255;
            rgb |= (uint32_t)((from * (span - at) + to * at + span / 2) / span) << shift;
        }
        return rgb;
    }
    return gradient_stop(g->colors[g->count - 1], backdrop);
}

/* Filter the two nearest tile samples across a repeat boundary. */
static bool gradient_seam(const sb_gradient *g, const int64_t *stops, const double *powers,
                          double sample, double extent, uint32_t backdrop, uint32_t *out) {
    double left;
    if (sample < 0.5) left = 0.5 - sample;
    else if (sample > extent - 0.5) left = extent - sample + 0.5;
    else return false;
    double right = 1 - left;
    double a = extent - 0.5, b = 0.5;
    int64_t ta = llround((g->reverse ? extent - a : a) * 100);
    int64_t tb = llround((g->reverse ? extent - b : b) * 100);
    uint32_t ca = gradient_color(g, stops, powers, ta, backdrop);
    uint32_t cb = gradient_color(g, stops, powers, tb, backdrop);
    uint32_t result = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        int x = (ca >> shift) & 255, y = (cb >> shift) & 255;
        result |= (uint32_t)llround(x * left + y * right) << shift;
    }
    *out = result;
    return true;
}

static int64_t gradient_offset(int at, int64_t origin, int64_t period) {
    int64_t t = (at - origin) % period;
    return t < 0 ? t + period : t;
}

/* Resolve a position or radius in physical pixels against the full
 * padding box. Keyword positions are stored relative to the midpoint. */
static double gradient_axis(int value, double size, int zoom, int64_t scale) {
    int pixels = 0;
    if (sb_object_is_length(value)) {
        pixels = sb_object_length_pixels(value);
        value = sb_object_length_far(value) ? 5000 : -5000;
    } else if (sb_object_is_calc(value)) sb_object_calc_parts(value, &value, &pixels);
    return (size * (5000 + value) + (double)pixels * (zoom ? zoom : 100) * scale) / 10000;
}

typedef struct { double x, y, radius, ratio; bool flat; } radial_geometry;
static radial_geometry radial_box(const sb_gradient *g, double w, double h, int zoom, int64_t scale) {
    double x = gradient_axis(g->center[0], w, zoom, scale);
    double y = gradient_axis(g->center[1], h, zoom, scale);
    double rx, ry;
    int size = g->radius[0];
    if (size <= SB_CLOSEST_SIDE) {
        bool near = size == SB_CLOSEST_SIDE || size == SB_CLOSEST_CORNER;
        bool corner = size == SB_FARTHEST_CORNER || size == SB_CLOSEST_CORNER;
        double a = near ? fmin(fabs(x), fabs(w - x)) : fmax(fabs(x), fabs(w - x));
        double b = near ? fmin(fabs(y), fabs(h - y)) : fmax(fabs(y), fabs(h - y));
        if (g->circle) rx = ry = corner ? hypot(a, b) : near ? fmin(a, b) : fmax(a, b);
        else {
            /* A corner ellipse keeps the aspect ratio of its side ellipse. */
            rx = corner ? a * sqrt(2.0) : a;
            ry = corner ? b * sqrt(2.0) : b;
        }
    } else {
        rx = gradient_axis(g->radius[0], w, zoom, scale);
        ry = g->circle ? rx : gradient_axis(g->radius[1], h, zoom, scale);
    }
    /* CSS Images 3 degeneracies: zero width mirrors the horizontal
     * distance, zero height uses the last color or the repeating average. */
    return (radial_geometry){x, y, rx, g->circle ? 1.0 : ry ? rx / ry : 0, rx > 0 && ry == 0};
}

/* Only the clipped, canvas-bounded intersection is narrowed to a desk
 * rectangle. Retain wide coordinates for scrolled and offscreen boxes. */
static int64_t pixel_edge(int64_t logical, int8_t remainder, int scale) {
    /* Remainders are in [-32, 31]. Bias by one pixel to round
     * negative and positive half-pixel ties toward the larger edge. */
    return logical * scale + (remainder * scale + 64 + 32) / 64 - 1;
}
static sb_clip_rect pixel_box(const sb_command *cmd, int64_t x, int64_t y, int scale) {
    return (sb_clip_rect){
        pixel_edge(x, cmd->edges.left, scale),
        pixel_edge(y, cmd->edges.top, scale),
        pixel_edge(x + cmd->w, cmd->edges.right, scale),
        pixel_edge(y + cmd->h, cmd->edges.bottom, scale)
    };
}
static struct desk_rect pixel_intersection(sb_clip_rect box, struct desk_rect clip) {
    sb_clip_rect area = sb_clip_intersect(box, (sb_clip_rect){clip.x, clip.y,
        (int64_t)clip.x + clip.w, (int64_t)clip.y + clip.h});
    if (!sb_clip_visible(area)) return (struct desk_rect){0};
    return (struct desk_rect){(int)area.left, (int)area.top,
                              (int)(area.right - area.left), (int)(area.bottom - area.top)};
}
static void fill_visible(struct desk_canvas *canvas, struct desk_rect r,
                         const sb_command *cmd) {
    if (cmd->transparency == 255) return;
    if (!cmd->transparency) {
        struct desk_canvas pixels = *canvas;
        pixels.width = desk_canvas_pixel_width(canvas);
        pixels.height = desk_canvas_pixel_height(canvas);
        pixels.clip = r;
        pixels.scale = 1;
        desk_fill(&pixels, r, cmd->color);
        canvas->pixel_writes = pixels.pixel_writes;
        return;
    }
    for (int y = 0; y < r.h; ++y) {
        uint32_t *row = canvas->pixels + (size_t)(r.y + y) * canvas->stride + r.x;
        for (int x = 0; x < r.w; ++x)
            row[x] = composite(cmd->color, row[x], cmd->transparency);
    }
    canvas->pixel_writes += (uint64_t)r.w * r.h;
}

typedef struct {
    int64_t origin, length;
    double spacing, phase;
    unsigned mode;
} tile_axis;

static tile_axis tile_geometry(unsigned mode, int64_t origin, int64_t area, int64_t length,
                               int position, int zoom, int64_t scale) {
    tile_axis axis = {.length = length, .mode = mode};
    if (mode == SB_TILE_ROUND) {
        /* CSS Backgrounds 3: choose a positive integral repeat count.
         * Gradients have no intrinsic ratio to transfer to the other axis. */
        int64_t count = (area + length / 2) / length;
        if (count < 1) count = 1;
        axis.spacing = (double)area / count;
        /* Match the phase of positioned gradients in Chrome: the offset
         * is measured with the requested size, before fitting repeats. */
        axis.origin = origin;
        axis.phase = gradient_axis(position, area - length, zoom, scale);
        return axis;
    }
    if (mode == SB_TILE_REPEAT) {
        /* Keep the fractional physical-pixel phase, but fold its integer
         * part into the origin so integral positions retain the fast path. */
        axis.phase = gradient_axis(position, area - length, zoom, scale);
        int64_t whole = (int64_t)floor(axis.phase);
        axis.origin = origin + whole;
        axis.phase -= whole;
        return axis;
    }
    if (mode == SB_TILE_SPACE) {
        int64_t count = area / length;
        if (count >= 2) {
            /* Place the outer tiles flush with the positioning area. Keep
             * the fractional distance between starts to avoid drift. */
            axis.origin = origin;
            axis.spacing = (double)(area - length) / (count - 1);
            return axis;
        }
        axis.mode = SB_TILE_ONCE;
    }
    axis.origin = origin + llround(gradient_axis(position, (double)(area - length) / scale, zoom, 1)) * scale;
    return axis;
}

static double tile_extent(tile_axis axis) {
    return axis.mode == SB_TILE_ROUND ? axis.spacing : axis.length;
}

/* Physical pixel centers relative to the tile. A negative result or a
 * sample beyond the tile is a gap. Keep round periods fractional. */
static double tile_sample(tile_axis axis, int at) {
    if (axis.mode == SB_TILE_REPEAT) {
        double offset = fmod(at - axis.origin - axis.phase + 0.5, axis.length);
        return offset < 0 ? offset + axis.length : offset;
    }
    double offset = at - axis.origin - axis.phase + 0.5;
    if (axis.mode == SB_TILE_ROUND) {
        offset = fmod(offset, axis.spacing);
        if (offset < 0) offset += axis.spacing;
    } else if (axis.mode == SB_TILE_SPACE) {
        double index = floor(offset / axis.spacing);
        offset -= llround(index * axis.spacing);
    }
    return offset;
}

static void fill_gradient(struct desk_canvas *canvas, struct desk_rect r,
                          const sb_style *style, int64_t x0, int64_t y0,
                          int64_t width, int64_t height, int zoom, uint32_t base, unsigned transparency) {
    const sb_gradient *g = &style->gradient;
    if (!r.w || !r.h || width <= 0 || height <= 0 || !g->count || g->count > SB_GRADIENT_STOPS) return;
    /* Resolve the tile against the positioning area before clipping. A
     * percentage offset is a share of the leftover space, even if negative. */
    int64_t w0 = width, h0 = height, scale = desk_canvas_scale(canvas);
    if (style->background_size[0] != INT_MIN)
        width = llround(gradient_axis(style->background_size[0], (double)w0 / scale, zoom, 1)) * scale;
    if (style->background_size[1] != INT_MIN)
        height = llround(gradient_axis(style->background_size[1], (double)h0 / scale, zoom, 1)) * scale;
    if (width <= 0 || height <= 0) {
        fill_visible(canvas, r, &(sb_command){.color = base, .transparency = transparency});
        return;
    }
    int64_t stops[SB_GRADIENT_STOPS];
    tile_axis ax = tile_geometry(style->background_repeat & 3, x0, w0, width,
                                 style->background_position[0], zoom, scale);
    tile_axis ay = tile_geometry(style->background_repeat >> 2, y0, h0, height,
                                 style->background_position[1], zoom, scale);
    double w = tile_extent(ax), h = tile_extent(ay);
    double extent = g->vertical ? h : w;
    int64_t period = g->vertical ? ay.length : ax.length;
    double dx = 0, dy = 0, line = 0;
    bool projected = g->angle || g->radial || g->conic;
    radial_geometry radial = {0};
    if (g->conic) {
        radial.x = gradient_axis(g->center[0], w, zoom, scale);
        radial.y = gradient_axis(g->center[1], h, zoom, scale);
    } else if (g->radial) {
        radial = radial_box(g, w, h, zoom, scale);
        line = radial.radius;
    } else if (g->angle) {
        /* Project the rectangle onto the CSS direction. For keywords the
         * normal to the other diagonal has components (height, width). */
        if (g->corner) {
            double norm = hypot(w, h);
            dx = h / norm;
            dy = w / norm;
            if (g->angle > 18000) dx = -dx;
            if (g->angle < 9000 || g->angle > 27000) dy = -dy;
        } else {
            double radians = g->angle * (3.14159265358979323846 / 18000);
            dx = sin(radians);
            dy = -cos(radians);
        }
        line = fabs(dx) * w + fabs(dy) * h;
    }
    /* The parser supplies both endpoints. Fix decreasing positions before
     * spacing each run of omitted interior stops between its neighbors. */
    int previous = 0;
    for (int i = 0; i < g->count; ++i) {
        int pos = g->positions[i];
        if (pos == (g->conic ? INT32_MIN : INT16_MIN)) continue;
        int64_t stop;
        if (g->conic) stop = pos;
        else if (projected && pos < 0) {
            if (pos <= -SB_CALC_BASE) {
                int64_t absolute = sb_signed_calc_exact(pos, 0, zoom);
                int64_t percent = sb_signed_calc_exact(pos, 1, zoom) - absolute;
                stop = (int64_t)llround(line * percent + absolute * scale);
            } else stop = (int64_t)llround(line * (-1 - pos) * 100);
        } else if (pos <= -SB_CALC_BASE) {
            /* Resolve against the full gradient line, never the dirty tile. */
            int64_t absolute = sb_signed_calc_exact(pos, 0, zoom);
            int64_t percent = sb_signed_calc_exact(pos, 1, zoom) - absolute;
            stop = llround((extent * percent + absolute * scale) / 100);
        } else if (pos < 0) stop = llround(extent * (-1 - pos));
        else {
            if (pos >= SB_GRADIENT_NEGATIVE) pos = SB_GRADIENT_NEGATIVE - pos;
            stop = scale * pos * (zoom ? zoom : 100) * (projected ? 100 : 1);
        }
        stops[i] = i && stop < stops[previous] ? stops[previous] : stop;
        int steps = i - previous;
        for (int j = 1; j < steps; ++j)
            stops[previous + j] = stops[previous] +
                ((stops[i] - stops[previous]) * j + steps / 2) / steps;
        previous = i;
    }
    /* CSS Images §3.4. The hint fixes the halfway color. Resolve its
     * exponent once per tile geometry, after distributing omitted stops. */
    double powers[SB_GRADIENT_STOPS];
    if (g->hints) for (int i = 1; i < g->count; ++i) {
        powers[i] = 1;
        if (!(g->hints & (1u << (i - 1)))) continue;
        int64_t from = stops[i - 2], span = stops[i] - from, at = stops[i - 1] - from;
        if (span && at * 2 != span)
            powers[i] = !at ? 0 : at == span ? INFINITY : log(0.5) / log((double)at / span);
    }
    int64_t at = gradient_offset(g->vertical ? r.y : r.x, g->vertical ? ay.origin : ax.origin, period);
    uint32_t *first = canvas->pixels + (size_t)r.y * canvas->stride + r.x;
    if (projected || g->translucent || style->background_repeat || ax.phase || ay.phase) {
        double start = tile_sample(ax, r.x);
        for (int y = 0; y < r.h; ++y) {
            double v = tile_sample(ay, r.y + y);
            uint32_t *row = first + (size_t)y * canvas->stride;
            double ty = (dy < 0 ? h - v : v) * fabs(dy);
            double u = start;
            for (int x = 0; x < r.w; ++x) {
                if (ax.mode != SB_TILE_REPEAT) u = tile_sample(ax, r.x + x);
                if (v < 0 || v >= h || u < 0 || u >= w) {
                    if (!transparency) row[x] = base;
                    else if (transparency != 255) row[x] = composite(base, row[x], transparency);
                    continue;
                }
                int64_t t;
                if (g->conic) {
                    /* Clockwise angles measured from the upward ray. Rotate
                     * the sample before looking up the unwrapped stops. */
                    double angle = atan2(u - radial.x, radial.y - v) * (180000.0 / 3.14159265358979323846);
                    t = (llround(angle) - 10*g->angle + 720000) % 360000;
                } else if (g->radial) {
                    double distance = hypot(u - radial.x, (v - radial.y) * radial.ratio);
                    /* Extremely flat ellipses may project far beyond the
                     * representable stop range. Keep repeating phase finite. */
                    double sample = distance * 10000;
                    if (sample >= (double)INT64_MAX / 2) {
                        int64_t cycle = stops[g->count - 1] - stops[0];
                        sample = g->repeating && cycle ? fmod(sample, (double)cycle) : stops[g->count - 1];
                    }
                    t = (int64_t)llround(sample);
                } else if (g->angle) {
                    double tx = (dx < 0 ? w - u : u) * fabs(dx);
                    t = (int64_t)llround((tx + ty) * 10000);
                } else {
                    double sample = g->vertical ? v : u;
                    t = llround((g->reverse ? extent - sample : sample) * 100);
                }
                uint32_t backdrop = base;
                if (g->translucent && transparency)
                    backdrop = transparency == 255 ? row[x] : composite(base, row[x], transparency);
                if (radial.flat)
                    row[x] = g->repeating ? gradient_average(g, stops, powers, stops[g->count - 1] - stops[0], backdrop)
                                          : gradient_stop(g->colors[g->count - 1], backdrop);
                else if (!projected && !g->repeating &&
                         (g->vertical ? ay.mode : ax.mode) == SB_TILE_REPEAT &&
                         gradient_seam(g, stops, powers, g->vertical ? v : u, extent, backdrop, &row[x])) {
                    /* Sampled across the repeat boundary. */
                } else row[x] = gradient_color(g, stops, powers, t, backdrop);
                if (++u >= w) u -= w;
            }
        }
    } else if (g->vertical) {
        for (int y = 0; y < r.h; ++y) {
            int64_t t = at * 100 + 50;
            uint32_t color = gradient_color(g, stops, powers, g->reverse ? period * 100 - t : t, 0);
            uint32_t *row = first + (size_t)y * canvas->stride;
            for (int x = 0; x < r.w; ++x) row[x] = color;
            if (++at == period) at = 0;
        }
    } else {
        for (int x = 0; x < r.w; ++x) {
            int64_t t = at * 100 + 50;
            first[x] = gradient_color(g, stops, powers, g->reverse ? period * 100 - t : t, 0);
            if (++at == period) at = 0;
        }
        for (int y = 1; y < r.h; ++y)
            memcpy(first + (size_t)y * canvas->stride, first, (size_t)r.w * sizeof(*first));
    }
    canvas->pixel_writes += (uint64_t)r.w * r.h;
}

/* A solid join runs from the outer vertex to the padding-box vertex.
 * Integrate the horizontal edge's share of a physical pixel by clipping
 * the linear ramp at 0 and 1. Distances are measured from the outer corner. */
static int64_t positive_square(int64_t x) { return x > 0 ? x * x : 0; }
static uint32_t corner_pixel(int64_t x, int64_t y, int64_t w, int64_t h,
                             uint32_t horizontal, uint32_t vertical, uint32_t dst) {
    int64_t d = x * h - y * w;
    if (d >= w) return composite(horizontal, dst, horizontal >> 24);
    if (d <= -h) return composite(vertical, dst, vertical >> 24);
    int64_t area = positive_square(d + h) - positive_square(d) -
                   positive_square(d + h - w) + positive_square(d - w);
    int64_t total = 2 * w * h;
    uint32_t a = composite(horizontal, dst, horizontal >> 24);
    uint32_t b = composite(vertical, dst, vertical >> 24);
    uint32_t result = 0;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        int64_t value = ((a >> shift) & 255) * area + ((b >> shift) & 255) * (total - area);
        result |= (uint32_t)(value / total) << shift;
    }
    return result;
}
static void fill_border_band(struct desk_canvas *canvas, struct desk_rect r,
                             const sb_command *cmd, const sb_style *style, const sb_layout *layout,
                             sb_clip_rect box) {
    int64_t scale = desk_canvas_scale(canvas);
    int64_t width = box.right - box.left, height = box.bottom - box.top;
    int64_t left = sb_scaled(layout, sb_border_width(style, 3)) * scale;
    int64_t right = sb_scaled(layout, sb_border_width(style, 1)) * scale;
    uint32_t horizontal = cmd->color | (uint32_t)cmd->transparency << 24;
    uint32_t start = sb_border_paint(style, 3), end = sb_border_paint(style, 1);
    for (int j = 0; j < r.h; ++j) {
        uint32_t *row = canvas->pixels + (size_t)(r.y + j) * canvas->stride + r.x;
        int64_t dy = r.y + j - box.top;
        if (cmd->border_join == 2) dy = height - 1 - dy;
        for (int i = 0; i < r.w; ++i) {
            int64_t dx = r.x + i - box.left;
            if (dx < left)
                row[i] = corner_pixel(dx, dy, left, height, horizontal, start, row[i]);
            else if (dx >= width - right)
                row[i] = corner_pixel(width - 1 - dx, dy, right, height, horizontal, end, row[i]);
            else row[i] = composite(cmd->color, row[i], cmd->transparency);
        }
    }
    canvas->pixel_writes += (uint64_t)r.w * r.h;
}

static int draw_decorations(struct desk_canvas *canvas, const sb_fallback *provider,
                            const sb_command *cmd, struct desk_rect r, const sb_style *style,
                            unsigned mask, bool focused, bool selected, sb_paint_budget *budget) {
    static const unsigned lines[] = {SB_UNDERLINE, SB_OVERLINE, SB_LINE_THROUGH};
    if (!style || r.w <= 0 || r.h <= 0) return 0;
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; ++i) {
        if (!(style->decorations & mask & lines[i])) continue;
        int thickness = i == 0 && focused && r.h >= 2 ? 2 : 1;
        int dy;
        if (i == 0) {
            dy = provider ? r.h - thickness : sb_atlas_measure(cmd->font_size, "").ascent + 2;
            if (dy > r.h - thickness) dy = r.h - thickness;
        } else dy = i == 1 ? 0 : r.h / 2;
        int64_t y = (int64_t)r.y + dy;
        if (y < INT32_MIN || y > INT32_MAX) continue;
        struct desk_rect line = {r.x, (int)y, r.w, thickness};
        struct desk_rect visible = desk_intersect(canvas->clip, line);
        if (budget && paint_charge(budget, paint_area(visible))) return -1;
        if (visible.w > 0 && visible.h > 0)
            desk_fill(canvas, visible, selected ? 0xffffff : focused ? 0x102a43
                                                                  : style->decoration_colors[i]);
    }
    return 0;
}

int sb_srvrui_paint_budgeted(const sb_view *v, struct desk_canvas *canvas, struct desk_rect frame,
                             int scroll_y, sb_paint_budget *budget) {
    if (!v || !canvas || frame.w <= 0 || frame.h <= 0 || frame.w != v->layout.width || scroll_y < 0)
        return -1;

    struct desk_rect saved = canvas->clip;
    /* Widget/text drawing uses logical clips. Box fills also retain the
     * physical clip so a fractional ancestor can end between two pixels. */
    struct { struct desk_rect logical, pixels; } clips[130];
    int scale = (int)desk_canvas_scale(canvas);
    size_t depth = 0;
    int result = 0;
    desk_clip(canvas, desk_intersect(saved, frame));
    struct desk_rect pixels = desk_canvas_physical_rect(canvas, canvas->clip);
    if (budget && paint_charge(budget, paint_area(canvas->clip))) {
        result = -1;
        goto done;
    }
    uint32_t background = 0xffffff;
    const sb_style *canvas_gradient = NULL;
    if (v->layout.canvas_source && v->layout.canvas_source <= v->doc.count) {
        const sb_style *style = &v->doc.nodes[v->layout.canvas_source - 1].style;
        if (style->gradient.count) canvas_gradient = style;
        if (style->has_background)
            background = composite(style->background, background, style->background_transparency);
    }
    if (canvas_gradient)
        fill_gradient(canvas, pixels, canvas_gradient,
                      (int64_t)frame.x * scale, ((int64_t)frame.y - scroll_y) * scale,
                      (int64_t)frame.w * scale, (int64_t)frame.h * scale, v->layout.zoom, background, 0);
    else desk_fill(canvas, frame, background);
    for (size_t i = 0; i < sb_paint_limit(&v->layout); i++) {
        const sb_command *cmd = sb_paint_at(&v->layout, i);
        if (budget && paint_charge(budget, SB_PAINT_COMMAND)) { result = -1; break; }
        if (cmd->op == SB_POP_CLIP) {
            if (!depth) {
                result = -1;
                break;
            }
            canvas->clip = clips[--depth].logical;
            pixels = clips[depth].pixels;
            continue;
        }
        int64_t x = (int64_t)frame.x + cmd->x;
        int64_t y = (int64_t)frame.y + cmd->y - scroll_y;
        struct desk_rect r = {0};
        if (x >= INT32_MIN && x <= INT32_MAX && y >= INT32_MIN && y <= INT32_MAX)
            r = (struct desk_rect){(int)x, (int)y, cmd->w, cmd->h};
        struct desk_rect visible = desk_intersect(canvas->clip, r);
        if (budget && paint_draw_op(cmd->op) && paint_charge(budget, paint_area(visible))) {
            result = -1;
            break;
        }
        if (cmd->op == SB_PUSH_CLIP) {
            if (depth == sizeof(clips) / sizeof(*clips)) {
                result = -1;
                break;
            }
            clips[depth].logical = canvas->clip;
            clips[depth++].pixels = pixels;
            if (!cmd->overflow_visible) {
                canvas->clip = visible;
                pixels = pixel_intersection(pixel_box(cmd, x, y, scale), pixels);
            }
        } else if (cmd->op == SB_FILL) {
            sb_clip_rect box = pixel_box(cmd, x, y, scale);
            struct desk_rect ink = pixel_intersection(box, pixels);
            if (!ink.w || !ink.h) continue;
            /* Charge in logical pixel areas, rounding up for any partial
             * coverage that was invisible in the logical rectangle. */
            uint64_t unit = (uint64_t)scale * scale;
            if (budget && paint_charge(budget, (paint_area(ink) + unit - 1) / unit)) {
                result = -1;
                break;
            }
            if (cmd->border_join && cmd->node < v->doc.count) {
                fill_border_band(canvas, ink, cmd, &v->doc.nodes[cmd->node].style, &v->layout, box);
                continue;
            }
            if (cmd->gradient_fill && cmd->node < v->doc.count) {
                const sb_style *style = &v->doc.nodes[cmd->node].style;
                int64_t width = box.right - box.left + (int64_t)cmd->gradient.extra_w * scale;
                int64_t height = box.bottom - box.top + (int64_t)cmd->gradient.extra_h * scale;
                if (width > 0 && height > 0) {
                    fill_gradient(canvas, ink, style, box.left + (int64_t)cmd->gradient.x * scale,
                                  box.top + (int64_t)cmd->gradient.y * scale,
                                  width, height, v->layout.zoom, cmd->color, cmd->transparency);
                    continue;
                }
            }
            fill_visible(canvas, ink, cmd);
        } else if (cmd->op == SB_IMAGE && visible.w > 0 && visible.h > 0 &&
                   cmd->node < v->doc.count) {
            draw_image(canvas, &v->doc.nodes[cmd->node], r, visible,
                       cmd->link && cmd->link == v->focused, v->layout.zoom);
        } else if (cmd->op == SB_CHECKBOX && visible.w > 0 && visible.h > 0 &&
                   cmd->node < v->doc.count) {
            draw_checkbox(canvas, &v->doc.nodes[cmd->node], r, v->focused == cmd->node);
        } else if (cmd->op == SB_FIELD && visible.w > 0 && visible.h > 0 &&
                   cmd->node < v->doc.count) {
            result = draw_field(v, canvas, cmd, r, frame, scroll_y);
            if (result) break;
        } else if (cmd->op == SB_CHOICE && visible.w > 0 && visible.h > 0 &&
                   cmd->node < v->doc.count) {
            result = draw_choice(v, canvas, cmd, r);
            if (result) break;
        } else if (cmd->op == SB_BUTTON && visible.w > 0 && visible.h > 0 &&
                   cmd->node < v->doc.count) {
            result = draw_button(v, canvas, cmd, r);
            if (result) break;
        } else if (cmd->op == SB_TEXT && canvas->clip.w && r.h &&
                   y < (int64_t)canvas->clip.y + canvas->clip.h && y + r.h > canvas->clip.y) {
            /* Paint against the actual clip, including possible glyph overhang. */
            bool focused = cmd->link && cmd->link == v->focused;
            uint32_t ink = focused ? 0x102a43 : cmd->color;
            if (focused)
                desk_fill(canvas, visible, 0xffdc77);
            const sb_fallback *provider = v->measure == measure ? v->context : NULL;
            if (provider && sb_atlas_covers(cmd->font_size, cmd->text)) provider = NULL;
            /* Selectable fallback text can belong to an img node. Generated
             * labels have no logical text offset and remain undecorated. */
            const sb_style *style = cmd->node < v->doc.count && cmd->text_offset != SIZE_MAX
                                        ? &v->doc.nodes[cmd->node].style : NULL;
            if (draw_decorations(canvas, provider, cmd, r, style, SB_UNDERLINE | SB_OVERLINE,
                                 focused, false, budget) ||
                draw_run(canvas, provider, cmd, r, ink) ||
                draw_decorations(canvas, provider, cmd, r, style, SB_LINE_THROUGH,
                                 focused, false, budget)) { result = -1; break; }
            if (cmd->text_offset != SIZE_MAX && v->anchor != v->focus) {
                size_t start = v->anchor < v->focus ? v->anchor : v->focus;
                size_t end = v->anchor < v->focus ? v->focus : v->anchor;
                size_t length = strlen(cmd->text);
                if (cmd->text_offset <= SIZE_MAX - length) {
                    size_t text_end = cmd->text_offset + length;
                    if (start < text_end && end > cmd->text_offset) {
                        size_t first = start > cmd->text_offset ? start - cmd->text_offset : 0;
                        size_t last = end < text_end ? end - cmd->text_offset : length;
                        /* Cover the entire rounded advance for whole runs,
                         * including the last fractional pixel of each glyph. */
                        bool whole = !first && last == length;
                        int left = whole ? 0 : sb_text_advance(v, cmd, first);
                        int right = whole ? cmd->w : sb_text_advance(v, cmd, last);
                        if (left > right) {
                            int tmp = left;
                            left = right;
                            right = tmp;
                        }
                        int64_t sx = x + left;
                        if (left >= 0 && right > left && sx >= INT32_MIN && sx <= INT32_MAX) {
                            struct desk_rect selection = {(int)sx, r.y, right - left, r.h};
                            struct desk_rect old_clip = canvas->clip;
                            desk_clip(canvas, desk_intersect(old_clip, selection));
                            desk_fill(canvas, selection, 0x205ca8);
                            result = draw_decorations(canvas, provider, cmd, r, style,
                                                      SB_UNDERLINE | SB_OVERLINE, focused, true, budget);
                            if (!result) result = draw_run(canvas, provider, cmd, r, 0xffffff);
                            if (!result) result = draw_decorations(canvas, provider, cmd, r, style,
                                                                   SB_LINE_THROUGH, focused, true, budget);
                            canvas->clip = old_clip;
                            if (result) break;
                        }
                    }
                }
            }
        }
    }
done:
    canvas->clip = saved;
    return depth ? -1 : result;
}

int sb_srvrui_paint(const sb_view *v, struct desk_canvas *canvas, struct desk_rect frame,
                    int scroll_y) {
    return sb_srvrui_paint_budgeted(v, canvas, frame, scroll_y, NULL);
}
