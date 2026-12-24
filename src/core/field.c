#include "core/internal.h"
#include <string.h>

/* Fields have fixed capacity, so edits and grapheme maps fit on the stack and
 * can be validated completely before changing the live model. */
static size_t field_length(const sb_field *field) {
    size_t n = 0;
    while (n < SB_FIELD_CAPACITY && field->data[n])
        ++n;
    return n;
}
static int utf8_step(const unsigned char *s, size_t left, size_t *step) {
    unsigned char c = s[0];
    unsigned n;
    uint32_t cp, minimum;
    if (c < 0x80) {
        *step = 1;
        return c != 0;
    }
    if (c >= 0xc2 && c <= 0xdf) {
        n = 2;
        cp = c & 31;
        minimum = 0x80;
    } else if (c >= 0xe0 && c <= 0xef) {
        n = 3;
        cp = c & 15;
        minimum = 0x800;
    } else if (c >= 0xf0 && c <= 0xf4) {
        n = 4;
        cp = c & 7;
        minimum = 0x10000;
    } else
        return 0;
    if (left < n)
        return 0;
    for (unsigned i = 1; i < n; ++i) {
        if ((s[i] & 0xc0) != 0x80)
            return 0;
        cp = (cp << 6) | (s[i] & 63);
    }
    if (cp < minimum || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff))
        return 0;
    *step = n;
    return 1;
}
static int boundary_map(const sb_view *v, const char *text, size_t length, unsigned char *map) {
    unsigned char utf8[SB_FIELD_CAPACITY] = {0};
    size_t i = 0, step;
    if (length >= SB_FIELD_CAPACITY)
        return -1;
    utf8[0] = 1;
    while (i < length) {
        if (!utf8_step((const unsigned char *)text + i, length - i, &step))
            return -1;
        i += step;
        utf8[i] = 1;
    }
    if (!v->boundaries) {
        memcpy(map, utf8, length + 1);
        return 0;
    }
    memset(map, 0, length + 1);
    if (v->boundaries(text, length, map) || !map[0] || !map[length])
        return -1;
    for (i = 0; i <= length; ++i)
        if (map[i] && !utf8[i])
            return -1;
    return 0;
}
static const sb_field *field_at(const sb_view *v, size_t target) {
    return v && target && target < v->doc.count ? v->doc.nodes[target].field : NULL;
}
static sb_field *focused_field(sb_view *v) {
    if (!v || v->dispatching || !v->focused || v->focused >= v->doc.count ||
        v->doc.nodes[v->focused].disabled)
        return NULL;
    return v->doc.nodes[v->focused].field;
}
const char *sb_view_field_value(const sb_view *v, size_t target) {
    const sb_field *f = field_at(v, target);
    return f ? f->data : NULL;
}
int sb_view_field_readonly(const sb_view *v, size_t target) {
    return field_at(v, target) && v->doc.nodes[target].readonly;
}
int sb_view_field_min_length(const sb_view *v, size_t target) {
    const sb_field *f = field_at(v, target);
    return f ? f->min_length : -1;
}
int sb_view_field_max_length(const sb_view *v, size_t target) {
    const sb_field *f = field_at(v, target);
    return f ? f->max_length : -1;
}
int sb_view_field_selection(const sb_view *v, size_t target, size_t *anchor, size_t *focus) {
    const sb_field *f = field_at(v, target);
    if (!f)
        return -1;
    if (anchor)
        *anchor = f->anchor;
    if (focus)
        *focus = f->focus;
    return 0;
}
int sb_view_field_select(sb_view *v, size_t anchor, size_t focus) {
    sb_field *f = focused_field(v);
    unsigned char map[SB_FIELD_CAPACITY];
    if (!f)
        return -1;
    size_t length = field_length(f);
    if (length >= SB_FIELD_CAPACITY || anchor > length || focus > length ||
        boundary_map(v, f->data, length, map) || !map[anchor] || !map[focus])
        return -1;
    f->anchor = anchor;
    f->focus = focus;
    v->composing = false;
    sb_field_scroll(v);
    return 0;
}
/* Produce a candidate, stripping CR and LF only after validating UTF-8.
 * Snap forward if the join creates a cluster around the new caret. */
static int replacement(const sb_view *v, const sb_field *source, const char *text, sb_field *out,
                       size_t *inserted) {
    unsigned char old_map[SB_FIELD_CAPACITY], new_map[SB_FIELD_CAPACITY];
    size_t length = field_length(source), text_length = strlen(text), step, used, count = 0;
    if (length >= SB_FIELD_CAPACITY || source->anchor > length || source->focus > length ||
        boundary_map(v, source->data, length, old_map) || !old_map[source->anchor] ||
        !old_map[source->focus])
        return -1;
    size_t first = source->anchor < source->focus ? source->anchor : source->focus;
    size_t last = source->anchor > source->focus ? source->anchor : source->focus;
    *out = *source;
    used = first;
    for (size_t i = 0; i < text_length; i += step) {
        if (!utf8_step((const unsigned char *)text + i, text_length - i, &step))
            return -1;
        if (step == 1 && (text[i] == '\r' || text[i] == '\n'))
            continue;
        if (step > SB_FIELD_CAPACITY - 1 - used)
            return -1;
        memcpy(out->data + used, text + i, step);
        used += step;
        count += step;
    }
    if (length - last > SB_FIELD_CAPACITY - 1 - used)
        return -1;
    size_t caret = used;
    memcpy(out->data + used, source->data + last, length - last + 1);
    used += length - last;
    if (boundary_map(v, out->data, used, new_map))
        return -1;
    while (caret < used && !new_map[caret])
        ++caret;
    out->anchor = out->focus = caret;
    if (inserted)
        *inserted = count;
    return 0;
}
static int commit(sb_view *v, sb_field *field, sb_field *candidate) {
    bool changed = strcmp(field->data, candidate->data) != 0;
    if (changed) {
        candidate->dirty = true;
        candidate->user_edited = true;
    }
    if (changed && (v->doc.has_validity || v->doc.has_placeholder)) {
        sb_control_transaction tx;
        v->dispatching = true;
        if (sb_field_begin(v, candidate, &tx)) {
            v->dispatching = false;
            return -1;
        }
        /* Input observes the new value and its style, even if the new
         * style removes focus and causes a subsequent change event. */
        v->composing = false;
        sb_field_scroll(v);
        sb_field_input(v);
        sb_control_end(v, &tx, true);
        return 0;
    }
    *field = *candidate;
    v->composing = false;
    sb_field_scroll(v);
    if (changed) sb_field_input(v);
    return 0;
}
int sb_view_field_insert(sb_view *v, const char *text) {
    sb_field *f = focused_field(v), next;
    if (!f || sb_view_field_readonly(v, v->focused) || !text ||
        replacement(v, f, text, &next, NULL))
        return -1;
    return commit(v, f, &next);
}
int sb_view_ax_set_text(sb_view *v, sb_ax_handle handle, const char *text) {
    sb_ax_node node;
    sb_field *field = focused_field(v), source, candidate;
    if (!field || !text || sb_view_ax_get(v, handle, &node) || !node.focused ||
        !(node.actions & SB_AX_EDIT))
        return -1;
    source = *field;
    source.anchor = 0;
    source.focus = field_length(field);
    if (replacement(v, &source, text, &candidate, NULL))
        return -1;
    return commit(v, field, &candidate);
}
int sb_view_field_preedit(sb_view *v, const char *text) {
    sb_field *f = focused_field(v), next;
    size_t inserted = 0;
    if (!f)
        return -1;
    v->composing = false;
    if (!text || !*text)
        return 0;
    if (sb_view_field_readonly(v, v->focused) || replacement(v, f, text, &next, &inserted))
        return -1;
    if (inserted) {
        v->preview = next;
        v->composing = true;
    }
    return 0;
}
int sb_view_field_edit(sb_view *v, sb_field_action action, int extend) {
    sb_field *f = focused_field(v), next;
    unsigned char map[SB_FIELD_CAPACITY];
    if (!f || action < SB_FIELD_LEFT || action > SB_FIELD_DELETE)
        return -1;
    if ((action == SB_FIELD_BACKSPACE || action == SB_FIELD_DELETE) &&
        sb_view_field_readonly(v, v->focused)) return -1;
    size_t length = field_length(f);
    if (length >= SB_FIELD_CAPACITY || f->anchor > length || f->focus > length ||
        boundary_map(v, f->data, length, map) || !map[f->anchor] || !map[f->focus])
        return -1;
    size_t first = f->anchor < f->focus ? f->anchor : f->focus;
    size_t last = f->anchor > f->focus ? f->anchor : f->focus;
    if (action == SB_FIELD_BACKSPACE || action == SB_FIELD_DELETE) {
        next = *f;
        if (first == last && action == SB_FIELD_BACKSPACE && first) {
            do {
                --first;
            } while (first && !map[first]);
        } else if (first == last && action == SB_FIELD_DELETE && last < length) {
            do {
                ++last;
            } while (last < length && !map[last]);
        }
        next.anchor = first;
        next.focus = last;
        sb_field candidate;
        if (replacement(v, &next, "", &candidate, NULL))
            return -1;
        return commit(v, f, &candidate);
    }
    size_t at = f->focus;
    if (action == SB_FIELD_HOME)
        at = 0;
    else if (action == SB_FIELD_END)
        at = length;
    else if (!extend && first != last)
        at = action == SB_FIELD_LEFT ? first : last;
    else if (action == SB_FIELD_LEFT && at) {
        do {
            --at;
        } while (at && !map[at]);
    } else if (action == SB_FIELD_RIGHT && at < length) {
        do {
            ++at;
        } while (at < length && !map[at]);
    }
    f->focus = at;
    if (!extend)
        f->anchor = at;
    v->composing = false;
    sb_field_scroll(v);
    return 0;
}
