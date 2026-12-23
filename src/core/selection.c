#include "core/internal.h"
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>

static int boundary(const char *text, size_t length, size_t at) {
    return at <= length && (at == length || ((unsigned char)text[at] & 0xc0) != 0x80);
}
static int text_boundary(const sb_view *v, size_t at) {
    return boundary(v->layout.plain_text, v->layout.text_length, at) &&
           (!v->layout.graphemes || v->layout.graphemes[at]);
}
const char *sb_view_text(const sb_view *v) {
    return v && v->layout.plain_text ? v->layout.plain_text : "";
}
int sb_view_select(sb_view *v, size_t anchor, size_t focus) {
    if (!v || !v->layout.plain_text || !text_boundary(v, anchor) || !text_boundary(v, focus))
        return -1;
    v->anchor = anchor;
    v->focus = focus;
    return 0;
}
const char *sb_view_selection(const sb_view *v, size_t *length) {
    size_t a, b;
    if (length)
        *length = 0;
    if (!v || !v->layout.plain_text || v->anchor == v->focus)
        return NULL;
    a = v->anchor < v->focus ? v->anchor : v->focus;
    b = v->anchor < v->focus ? v->focus : v->anchor;
    if (b > v->layout.text_length)
        return NULL;
    if (length)
        *length = b - a;
    return v->layout.plain_text + a;
}
/* The metrics provider takes a NUL-terminated run, so copy the requested
 * prefix instead of changing a command or the shared text tape. */
static int temporary_allowed(const sb_view *v, size_t bytes) {
    return v->used <= v->limits.memory_bytes && bytes <= v->limits.memory_bytes - v->used;
}
int sb_text_advance(const sb_view *v, const sb_command *c, size_t bytes) {
    char small[256], *copy = small;
    const char *prefix;
    size_t length;
    int width;
    if (!v || !v->measure || !c || !c->text || bytes == SIZE_MAX)
        return -1;
    length = strlen(c->text);
    if (!boundary(c->text, length, bytes))
        return -1;
    if (v->run_advance) {
        width = v->run_advance(c->font_size, c->text, bytes);
        if (width >= 0)
            return width;
    }
    if (!bytes)
        prefix = "";
    else if (bytes == length)
        prefix = c->text;
    else {
        if (bytes >= sizeof(small)) {
            if (!temporary_allowed(v, bytes + 1))
                return -1;
            copy = malloc(bytes + 1);
            if (!copy)
                return -1;
        }
        memcpy(copy, c->text, bytes);
        copy[bytes] = 0;
        prefix = copy;
    }
    width = v->measure(v->context, c->font_size, prefix).width;
    if (copy != small)
        free(copy);
    return width < 0 ? -1 : width;
}
typedef struct {
    int64_t left, top, right, bottom;
} rect;
static rect bounds(const sb_command *c) {
    return (rect){c->x, c->y, (int64_t)c->x + c->w, (int64_t)c->y + c->h};
}
static rect intersection(rect a, rect b) {
    return (rect){a.left > b.left ? a.left : b.left, a.top > b.top ? a.top : b.top,
                  a.right < b.right ? a.right : b.right, a.bottom < b.bottom ? a.bottom : b.bottom};
}
static int visible(rect r) { return r.left < r.right && r.top < r.bottom; }
static uint64_t distance(int64_t x, int64_t lo, int64_t hi) {
    if (x < lo)
        return (uint64_t)(lo - x);
    if (x > hi)
        return (uint64_t)(x - hi);
    return 0;
}
/* Locate the two neighboring UTF-8 boundaries by a binary search over byte
 * positions. Each probe measures a real prefix, preserving variable widths. */
size_t sb_run_caret(const sb_view *v, const sb_command *c, int64_t x) {
    size_t len = strlen(c->text), lo = 0, hi = len;
    int64_t relative = x - c->x;
    if (v->run_caret) {
        int position = relative < INT_MIN ? INT_MIN : relative > INT_MAX ? INT_MAX : (int)relative;
        size_t shaped = v->run_caret(c->font_size, c->text, position);
        if (shaped != SIZE_MAX && boundary(c->text, len, shaped))
            return shaped;
    }
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int width;
        while (mid > lo && ((unsigned char)c->text[mid] & 0xc0) == 0x80)
            mid--;
        width = sb_text_advance(v, c, mid);
        if (width < 0)
            return SIZE_MAX;
        if ((int64_t)width < relative) {
            size_t next = mid + 1;
            while (next < len && ((unsigned char)c->text[next] & 0xc0) == 0x80)
                next++;
            lo = next;
        } else
            hi = mid;
    }
    if (lo) {
        size_t prev = lo - 1;
        int left, right;
        while (prev && ((unsigned char)c->text[prev] & 0xc0) == 0x80)
            prev--;
        left = sb_text_advance(v, c, prev);
        right = sb_text_advance(v, c, lo);
        if (left < 0 || right < 0)
            return SIZE_MAX;
        if (distance(relative, left, left) <= distance(relative, right, right))
            return prev;
    }
    return lo;
}
/* A cluster may cross a styled run. When a shaped or fallback caret lands
 * inside it, move to a legal global boundary; compare measured positions when
 * both boundaries are in the run and otherwise use the nearest byte boundary. */
static size_t snap_caret(const sb_view *v, const sb_command *c, size_t offset, int64_t x) {
    size_t at = c->text_offset + offset, left = at, right = at;
    size_t run_end = c->text_offset + strlen(c->text);
    if (!v->layout.graphemes || text_boundary(v, at))
        return at;
    while (left && !text_boundary(v, left))
        --left;
    while (right < v->layout.text_length && !text_boundary(v, right))
        ++right;
    if (!text_boundary(v, left))
        return text_boundary(v, right) ? right : SIZE_MAX;
    if (!text_boundary(v, right))
        return left;
    if (left >= c->text_offset && right <= run_end) {
        int a = sb_text_advance(v, c, left - c->text_offset);
        int b = sb_text_advance(v, c, right - c->text_offset);
        if (a >= 0 && b >= 0)
            return distance(x - c->x, a, a) <= distance(x - c->x, b, b) ? left : right;
    }
    return at - left <= right - at ? left : right;
}
size_t sb_view_caret_at(const sb_view *v, int x, int y) {
    rect clips[130];
    size_t depth = 0;
    const sb_command *best = NULL;
    rect best_rect = {0};
    uint64_t best_y = UINT64_MAX, best_x = UINT64_MAX;
    int blocked = 0, best_under_point = 0;
    if (!v || !v->layout.plain_text || !v->layout.commands)
        return SIZE_MAX;
    clips[0] = (rect){0, 0, v->layout.width, v->layout.height};
    for (size_t i = 0; i < sb_paint_limit(&v->layout); i++) {
        const sb_command *c = sb_paint_at(&v->layout, i);
        if (c->op == SB_PUSH_CLIP) {
            if (depth + 1 >= sizeof(clips) / sizeof(clips[0]))
                return SIZE_MAX;
            clips[depth + 1] = c->overflow_visible ? clips[depth] : intersection(clips[depth], bounds(c));
            depth++;
        } else if (c->op == SB_POP_CLIP) {
            if (!depth)
                return SIZE_MAX;
            depth--;
        } else if (c->op == SB_FILL || c->op == SB_IMAGE || sb_control_op(c->op)) {
            rect r = intersection(clips[depth], bounds(c));
            if (best && x >= best_rect.left && x < best_rect.right &&
                y >= best_rect.top && y < best_rect.bottom && x >= r.left && x < r.right &&
                y >= r.top && y < r.bottom) {
                best = NULL;
                best_y = best_x = UINT64_MAX;
                best_under_point = 0;
                blocked = 1;
            }
        } else if (c->op == SB_TEXT && c->text && c->text_offset != SIZE_MAX) {
            rect r = intersection(clips[depth], bounds(c));
            uint64_t dy, dx;
            int under_point;
            if (!visible(r))
                continue;
            under_point = x >= r.left && x < r.right && y >= r.top && y < r.bottom;
            if (blocked && !under_point) continue;
            dy = distance(y, r.top, r.bottom - 1);
            dx = distance(x, r.left, r.right);
            if (dy > best_y || (dy == best_y && dx > best_x) ||
                (dy == best_y && dx == best_x && best_under_point && !under_point))
                continue;
            best = c;
            best_rect = r;
            best_y = dy;
            best_x = dx;
            best_under_point = under_point;
            if (under_point) blocked = 0;
        }
    }
    if (best) {
        int64_t point = x < best_rect.left    ? best_rect.left
                        : x > best_rect.right ? best_rect.right
                                              : x;
        size_t off = sb_run_caret(v, best, point);
        if (off != SIZE_MAX && best->text_offset <= v->layout.text_length &&
            off <= v->layout.text_length - best->text_offset)
            return snap_caret(v, best, off, point);
    }
    return SIZE_MAX;
}
static unsigned char folded(unsigned char c, int match_case) {
    return !match_case && c >= 'A' && c <= 'Z' ? (unsigned char)(c + 32) : c;
}
/* Text commands are indexed in tape order. Walk clipped ranges once alongside
 * the KMP scan; unpainted separators remain searchable between visible runs. */
static void next_clipped(const sb_layout *layout, size_t *index, size_t *start, size_t *end) {
    while (layout->commands && *index < sb_text_limit(layout)) {
        const sb_command *c = sb_text_at(layout, (*index)++);
        size_t n;
        if (c->op != SB_TEXT || !c->fully_clipped || !c->text || c->text_offset == SIZE_MAX ||
            c->text_offset >= layout->text_length)
            continue;
        n = strlen(c->text);
        if (n > layout->text_length - c->text_offset)
            n = layout->text_length - c->text_offset;
        if (!n)
            continue;
        *start = c->text_offset;
        *end = c->text_offset + n;
        return;
    }
    *start = *end = layout->text_length;
}
int sb_view_find(sb_view *v, const char *query, int flags) {
    int reverse = (flags & SB_FIND_REVERSE) != 0;
    int match_case = (flags & SB_FIND_MATCH_CASE) != 0;
    size_t local_failure[256];
    size_t qlen, length, *failure = local_failure, j = 0, first = SIZE_MAX, chosen = SIZE_MAX,
                         threshold;
    const char *text;
    size_t clipped_index = 0, clipped_start = 0, clipped_end = 0;
    if (!v || !query || !*query || !v->layout.plain_text)
        return 0;
    text = v->layout.plain_text;
    length = v->layout.text_length;
    qlen = strlen(query);
    if (qlen > length || qlen > SIZE_MAX / sizeof(*failure))
        return 0;
    if (qlen > sizeof(local_failure) / sizeof(local_failure[0])) {
        size_t bytes = qlen * sizeof(*failure);
        if (!temporary_allowed(v, bytes))
            return 0;
        failure = malloc(bytes);
        if (!failure)
            return 0;
    }
    failure[0] = 0;
    for (size_t i = 1; i < qlen; i++) {
        while (j && folded((unsigned char)query[i], match_case) !=
                        folded((unsigned char)query[j], match_case))
            j = failure[j - 1];
        if (folded((unsigned char)query[i], match_case) ==
            folded((unsigned char)query[j], match_case))
            j++;
        failure[i] = j;
    }
    threshold = reverse ? (v->anchor < v->focus ? v->anchor : v->focus)
                        : (v->anchor > v->focus ? v->anchor : v->focus);
    j = 0;
    for (size_t i = 0; i < length; i++) {
        while (i >= clipped_end && clipped_end < length)
            next_clipped(&v->layout, &clipped_index, &clipped_start, &clipped_end);
        if (i >= clipped_start && i < clipped_end) {
            j = 0;
            continue;
        }
        while (j && folded((unsigned char)text[i], match_case) !=
                        folded((unsigned char)query[j], match_case))
            j = failure[j - 1];
        if (folded((unsigned char)text[i], match_case) ==
            folded((unsigned char)query[j], match_case))
            j++;
        if (j == qlen) {
            size_t start = i + 1 - qlen;
            if (text_boundary(v, start) && text_boundary(v, i + 1)) {
                if (reverse) {
                    first = start;
                    if (i + 1 <= threshold)
                        chosen = start;
                } else {
                    if (first == SIZE_MAX)
                        first = start;
                    if (chosen == SIZE_MAX && start >= threshold)
                        chosen = start;
                }
            }
            j = failure[j - 1];
        }
    }
    if (failure != local_failure)
        free(failure);
    if (chosen == SIZE_MAX)
        chosen = first;
    if (chosen == SIZE_MAX)
        return 0;
    v->anchor = chosen;
    v->focus = chosen + qlen;
    return 1;
}
static int range_y(const sb_view *v, size_t a, size_t b) {
    if (!v->layout.commands)
        return -1;
    for (size_t i = 0; i < sb_text_limit(&v->layout); i++) {
        const sb_command *c = sb_text_at(&v->layout, i);
        size_t len;
        if (c->op != SB_TEXT || c->fully_clipped || !c->text || c->text_offset == SIZE_MAX)
            continue;
        len = strlen(c->text);
        if (c->text_offset < b && c->text_offset <= a && len > a - c->text_offset)
            return c->y < 0 ? 0 : c->y;
        if (c->text_offset >= a && c->text_offset < b)
            return c->y < 0 ? 0 : c->y;
    }
    return -1;
}
int sb_view_selection_y(const sb_view *v) {
    if (!v || !v->layout.plain_text || v->anchor == v->focus)
        return -1;
    return v->anchor < v->focus ? range_y(v, v->anchor, v->focus) : range_y(v, v->focus, v->anchor);
}
int sb_view_text_y(const sb_view *v, size_t offset) {
    if (!v || offset >= v->layout.text_length ||
        !boundary(v->layout.plain_text, v->layout.text_length, offset))
        return -1;
    return range_y(v, offset, offset + 1);
}

/* A logical tape offset changes when media queries hide or reveal earlier
 * nodes. Node indices remain stable while restyling the same HTML; retain an
 * offset from that node's first laid-out run instead. */
static size_t first_source_offset(const sb_view *v, size_t node) {
    size_t i;
    for (i = 0; i < sb_text_limit(&v->layout); ++i) {
        const sb_command *c = sb_text_at(&v->layout, i);
        if (c->op == SB_TEXT && c->node == node && c->text && c->text_offset != SIZE_MAX)
            return c->text_offset;
    }
    return SIZE_MAX;
}
static void capture_source(const sb_view *v, size_t anchor, sb_scroll_position *p) {
    size_t i, node = 0, first;
    if (anchor == SIZE_MAX) return;
    for (i = 0; i < sb_text_limit(&v->layout); ++i) {
        const sb_command *c = sb_text_at(&v->layout, i);
        size_t len;
        if (c->op != SB_TEXT || c->fully_clipped || !c->text ||
            c->text_offset == SIZE_MAX || !c->node || c->node >= v->doc.count) continue;
        len = strlen(c->text);
        if (c->text_offset <= anchor && anchor - c->text_offset < len) {
            node = c->node;
            break;
        }
    }
    if (!node) return;
    first = first_source_offset(v, node);
    if (first <= anchor) { p->source_node = node; p->source_offset = anchor - first; }
}
static int source_line(const sb_view *v, size_t node, size_t relative) {
    size_t i, first, target;
    if (!node || node >= v->doc.count) return -1;
    first = first_source_offset(v, node);
    if (first == SIZE_MAX || relative > SIZE_MAX - first) return -1;
    target = first + relative;
    for (i = 0; i < sb_text_limit(&v->layout); ++i) {
        const sb_command *c = sb_text_at(&v->layout, i);
        size_t len;
        if (c->op != SB_TEXT || c->node != node || c->fully_clipped || !c->text ||
            c->text_offset == SIZE_MAX) continue;
        len = strlen(c->text);
        if ((c->text_offset <= target && target - c->text_offset < len) ||
            c->text_offset > target) return c->y < 0 ? 0 : c->y;
    }
    return -1;
}
sb_scroll_position sb_view_capture_scroll(const sb_view *v, int offset) {
    sb_scroll_position p = {0};
    size_t anchor;
    if (!v || offset <= 0) return p;
    anchor = sb_view_caret_at(v, 0, offset);
    p.offset = offset; p.width = v->layout.width; p.height = sb_view_height(v);
    p.zoom = sb_view_zoom(v); p.line_y = sb_view_text_y(v, anchor); p.text_offset = anchor;
    if (v->doc.has_media) capture_source(v, anchor, &p);
    return p;
}

int sb_view_restore_scroll(const sb_view *v, sb_scroll_position p) {
    if (!v || p.offset <= 0)
        return 0;
    if (!p.width || p.zoom <= 0 || (p.width == v->layout.width && p.zoom == sb_view_zoom(v)))
        return p.offset;
    int line = p.source_node ? source_line(v, p.source_node, p.source_offset)
                             : sb_view_text_y(v, p.text_offset);
    int64_t delta = (int64_t)p.offset - p.line_y;
    int64_t result = p.offset;
    /* In a long image or other text-free area, scale the page fraction
     * instead of anchoring to a distant paragraph. */
    if (line >= 0 && p.line_y >= 0 && delta >= -128 && delta <= 128)
        result = line + delta * sb_view_zoom(v) / p.zoom;
    else if (p.height > 0)
        result = (int64_t)p.offset * sb_view_height(v) / p.height;
    return result <= 0 ? 0 : result > INT_MAX ? INT_MAX : (int)result;
}
