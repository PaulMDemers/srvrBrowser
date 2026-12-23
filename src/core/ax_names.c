#include "core/internal.h"

/* One raw stream and subtree ranges let nested names share traversal work.
 * Output strings are normalized once, directly into the destination arena. */
typedef struct {
    sb_arena *arena;
    char *data;
    size_t length, capacity;
} stream;
typedef struct {
    size_t start, end;
} range;
typedef struct {
    size_t node, next;
    bool block;
} frame;
typedef struct {
    char *out;
    size_t length;
    bool pending;
} normalizer;

static bool ws(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}
static int append(stream *s, const char *text, size_t length) {
    if (length > SIZE_MAX - s->length)
        return -1;
    size_t needed = s->length + length;
    if (needed > s->capacity) {
        size_t cap = s->capacity ? s->capacity : 256;
        while (cap < needed) {
            if (cap > SIZE_MAX / 2) {
                cap = needed;
                break;
            }
            cap *= 2;
        }
        char *next = sb_alloc(s->arena, cap);
        if (!next)
            return -1;
        if (s->length)
            memcpy(next, s->data, s->length);
        s->data = next;
        s->capacity = cap;
    }
    if (length)
        memcpy(s->data + s->length, text, length);
    s->length = needed;
    return 0;
}
static void feed(normalizer *n, const char *text, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        if (ws((unsigned char)text[i])) {
            if (n->length)
                n->pending = true;
        } else {
            if (n->pending) {
                if (n->out)
                    n->out[n->length] = ' ';
                ++n->length;
            }
            if (n->out)
                n->out[n->length] = text[i];
            ++n->length;
            n->pending = false;
        }
    }
}
static const char *normalized(sb_arena *arena, const char *text, size_t length) {
    normalizer size = {0}, out = {0};
    feed(&size, text, length);
    if (!size.length)
        return "";
    if (size.length == SIZE_MAX)
        return NULL;
    out.out = sb_alloc(arena, size.length + 1);
    if (!out.out)
        return NULL;
    feed(&out, text, length);
    out.out[out.length] = 0;
    return out.out;
}
static bool is_tag(const sb_node *n, const char *tag) { return n->tag && !strcmp(n->tag, tag); }
static bool skip_content(const sb_node *n) {
    return sb_control_node(n) || is_tag(n, "input") || is_tag(n, "button") || is_tag(n, "select") ||
           is_tag(n, "option");
}
static bool visible(const sb_ax_box *box) { return box->w > 0 && box->h > 0; }
static bool whitespace_only(const char *text) {
    while (*text)
        if (!ws((unsigned char)*text++))
            return false;
    return true;
}

static int collect(const sb_view *v, const sb_ax_box *boxes, range *ranges, stream *s,
                   size_t *heads, size_t *tails, size_t *next_label) {
    const sb_document *doc = &v->doc;
    frame stack[130];
    size_t depth = 0;
    stack[0] = (frame){.node = 0};
    while (1) {
        frame *f = &stack[depth];
        const sb_node *n = &doc->nodes[f->node];
        if (!f->next) {
            ranges[f->node].start = s->length;
            if (n->style.display == SB_NONE) {
                ranges[f->node].end = s->length;
                if (!depth)
                    break;
                --depth;
                continue;
            }
            if (heads && is_tag(n, "label") && n->labeled_control &&
                n->labeled_control < doc->count) {
                size_t target = n->labeled_control;
                if (tails[target])
                    next_label[tails[target]] = f->node;
                else
                    heads[target] = f->node;
                tails[target] = f->node;
            }
            if (!n->tag && n->text && (visible(&boxes[f->node]) || whitespace_only(n->text))) {
                if (append(s, n->text, strlen(n->text)))
                    return -1;
            } else if (is_tag(n, "br")) {
                if (append(s, " ", 1))
                    return -1;
            } else if (is_tag(n, "img") && n->alt && visible(&boxes[f->node])) {
                if (append(s, " ", 1) || append(s, n->alt, strlen(n->alt)) || append(s, " ", 1))
                    return -1;
            }
            f->block = n->tag && n->style.display == SB_BLOCK;
            if (f->block && append(s, " ", 1))
                return -1;
            f->next = skip_content(n) ? SIZE_MAX : n->first;
            /* SIZE_MAX means no children but still finalize the node. */
            if (!f->next)
                f->next = SIZE_MAX;
        }
        if (f->next != SIZE_MAX) {
            size_t child = f->next;
            if (child >= doc->count || depth + 1 >= sizeof(stack) / sizeof(stack[0]))
                return -1;
            f->next = doc->nodes[child].next;
            if (!f->next)
                f->next = SIZE_MAX;
            stack[++depth] = (frame){.node = child};
            continue;
        }
        if (f->block && append(s, " ", 1))
            return -1;
        ranges[f->node].end = s->length;
        if (!depth)
            break;
        --depth;
    }
    return 0;
}
static const char *label_name(sb_arena *arena, const stream *s, const range *ranges,
                              const size_t *heads, const size_t *next, size_t control) {
    normalizer length = {0}, output = {0};
    for (size_t i = heads[control]; i; i = next[i]) {
        feed(&length, " ", 1);
        if (ranges[i].end > ranges[i].start)
            feed(&length, s->data + ranges[i].start, ranges[i].end - ranges[i].start);
    }
    if (!length.length)
        return "";
    if (length.length == SIZE_MAX)
        return NULL;
    output.out = sb_alloc(arena, length.length + 1);
    if (!output.out)
        return NULL;
    for (size_t i = heads[control]; i; i = next[i]) {
        feed(&output, " ", 1);
        if (ranges[i].end > ranges[i].start)
            feed(&output, s->data + ranges[i].start, ranges[i].end - ranges[i].start);
    }
    output.out[output.length] = 0;
    return output.out;
}
int sb_ax_names(const sb_view *v, const sb_ax_box *boxes, sb_ax_entry *entries, sb_arena *arena) {
    sb_arena scratch;
    range *ranges;
    size_t *heads = NULL, *tails = NULL, *next = NULL;
    stream text;
    int result = -1;
    if (!v || !boxes || !entries || !arena || arena->view != v || !v->doc.count || !v->doc.nodes)
        return -1;
    size_t count = v->doc.count;
    if (count > SIZE_MAX / sizeof(*ranges) || count > SIZE_MAX / sizeof(*heads))
        return -1;
    scratch = (sb_arena){.view = arena->view};
    ranges = sb_alloc(&scratch, count * sizeof(*ranges));
    if (!ranges)
        goto done;
    for (size_t i = 0; i < count; ++i) {
        if (!v->doc.nodes[i].labeled_control)
            continue;
        heads = sb_alloc(&scratch, count * sizeof(*heads));
        tails = sb_alloc(&scratch, count * sizeof(*tails));
        next = sb_alloc(&scratch, count * sizeof(*next));
        if (!heads || !tails || !next)
            goto done;
        break;
    }
    text = (stream){.arena = &scratch};
    if (collect(v, boxes, ranges, &text, heads, tails, next))
        goto done;
    for (size_t i = 0; i < count; ++i) {
        sb_ax_role role = entries[i].role;
        const sb_node *n = &v->doc.nodes[i];
        const char *name = NULL;
        if (role == SB_AX_NONE)
            continue;
        if (n->aria_label) {
            name = normalized(arena, n->aria_label, strlen(n->aria_label));
            if (!name)
                goto done;
            if (!*name)
                name = NULL;
        }
        if (!name && role == SB_AX_DOCUMENT) {
            const char *title = v->doc.title ? v->doc.title : "";
            name = normalized(arena, title, strlen(title));
        } else if (!name && role == SB_AX_TEXT) {
            const char *value = n->text ? n->text : "";
            name = normalized(arena, value, strlen(value));
        } else if (!name && role == SB_AX_IMAGE) {
            const char *value = n->alt ? n->alt : "";
            name = normalized(arena, value, strlen(value));
        } else if (!name && role == SB_AX_BUTTON) {
            const char *value = n->button ? n->button : "";
            name = normalized(arena, value, strlen(value));
        } else if (!name && (role == SB_AX_LINK || role == SB_AX_HEADING)) {
            size_t len = ranges[i].end - ranges[i].start;
            name = len ? normalized(arena, text.data + ranges[i].start, len) : "";
        } else if (!name &&
                   (role == SB_AX_FIELD || role == SB_AX_CHECKBOX || role == SB_AX_SELECT)) {
            name = heads ? label_name(arena, &text, ranges, heads, next, i) : "";
        }
        if (!name)
            goto done;
        entries[i].name = name;
    }
    result = 0;
done:
    sb_release(&scratch);
    return result;
}
