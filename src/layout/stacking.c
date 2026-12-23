#include "core/internal.h"
#include <stdlib.h>

/* Each layer has two parents. The nearest enclosing layer owns its raw
 * command range. The nearest actual stacking context owns its paint level.
 * A positioned box with z-index:auto participates at zero without isolating
 * its descendants. A numeric zero does isolate them (CSS 2 Appendix E). */
typedef struct entry entry;
struct entry {
    const sb_layer *layer;
    entry *parent, *scope, *limit;
    size_t depth, clip, begin, end, extra;
};
typedef struct { size_t parent, pop; } clip_pair;
typedef struct {
    sb_layout *layout;
    clip_pair *clips;
    entry **levels;
    size_t used;
} traversal;

static int by_start(const void *a, const void *b) {
    const sb_layer *x = ((const entry *)a)->layer, *y = ((const entry *)b)->layer;
    return (x->first > y->first) - (x->first < y->first);
}

/* Compare at the first point where the paths diverge. A deferred sibling
 * retains its original insertion point even if laid out after later boxes. */
static int by_level(const void *a, const void *b) {
    const entry *x = *(entry *const *)a, *y = *(entry *const *)b;
    if (x->scope != y->scope) return x->scope < y->scope ? -1 : 1;
    if (x->layer->z != y->layer->z) return x->layer->z < y->layer->z ? -1 : 1;
    if (x == y) return 0;
    size_t dx = x->depth, dy = y->depth;
    while (x->depth > y->depth) x = x->parent;
    while (y->depth > x->depth) y = y->parent;
    if (x == y) return dx < dy ? -1 : 1;
    while (x->parent != y->parent) { x = x->parent; y = y->parent; }
    const sb_layer *l = x->layer, *r = y->layer;
    if (l->anchor != r->anchor) return l->anchor < r->anchor ? -1 : 1;
    if (l->sequence != r->sequence) return l->sequence < r->sequence ? -1 : 1;
    return l->first < r->first ? -1 : 1;
}

/* Parse balanced layers and clips in one pass. Entries in each subtree
 * form a contiguous interval, so normal flow can skip them in constant time. */
static int index_ranges(traversal *t, entry *root, size_t n) {
    sb_layout *l = t->layout;
    entry *current = root, *next = root + 1;
    size_t clip = SIZE_MAX, depth = 0;
    root->clip = SIZE_MAX;
    root->limit = next + n;
    for (size_t i = 0; i < l->count; ++i) {
        if (next < root->limit && next->layer->first == i) {
            const sb_layer *p = next->layer;
            if (clip == SIZE_MAX || p->parent_clip != clip || p->after <= i ||
                p->after > current->layer->after || current->clip == SIZE_MAX) return -1;
            next->parent = current;
            next->depth = current->depth + 1;
            next->scope = current->layer->auto_z ? current->scope : current;
            next->clip = SIZE_MAX;
            current = next++;
        }
        sb_op op = l->commands[i].op;
        if (op == SB_PUSH_CLIP) {
            if (++depth > 130) return -1;
            if (current->clip == SIZE_MAX) current->clip = i;
            t->clips[i].parent = clip;
            clip = i;
        } else if (op == SB_POP_CLIP) {
            if (!depth || clip == current->layer->parent_clip ||
                (clip == current->clip && current->layer->after != i + 1)) return -1;
            t->clips[clip].pop = i;
            clip = t->clips[clip].parent;
            --depth;
        }
        if (current != root && current->layer->after == i + 1) {
            if (clip != current->layer->parent_clip) return -1;
            current->limit = next;
            current = current->parent;
        }
    }
    return depth || current != root || next != root->limit ? -1 : 0;
}

static void copy_commands(traversal *t, size_t from, size_t to) {
    for (size_t i = from; i < to; ++i) t->layout->paint_order[t->used++] = i;
}

static void paint_entry(traversal *, const entry *);

/* The box can move across ancestor backgrounds, but never out of the
 * ancestor clips. Reuse the raw push/pop commands around its new location. */
static void paint_clipped(traversal *t, const entry *e, size_t clip) {
    t->used += e->extra;
    size_t start = t->used;
    for (size_t c = clip; c != e->scope->clip; c = t->clips[c].parent)
        if (!t->layout->commands[c].overflow_visible)
            t->layout->paint_order[--start] = c;
    paint_entry(t, e);
    for (size_t c = clip; c != e->scope->clip; c = t->clips[c].parent)
        if (!t->layout->commands[c].overflow_visible)
            t->layout->paint_order[t->used++] = t->clips[c].pop;
}

static void paint_entry(traversal *t, const entry *e) {
    size_t start = e->layer->first, end = e->layer->after;
    if (e->clip == SIZE_MAX) { copy_commands(t, start, end); return; }
    copy_commands(t, start, e->clip + 1);
    size_t k = e->begin;
    while (k < e->end && t->levels[k]->layer->z < 0) {
        entry *child = t->levels[k++];
        paint_clipped(t, child, child->layer->parent_clip);
    }
    size_t cursor = e->clip + 1;
    for (const entry *child = e + 1; child < e->limit; child = child->limit) {
        copy_commands(t, cursor, child->layer->first);
        cursor = child->layer->after;
    }
    size_t pop = t->clips[e->clip].pop;
    copy_commands(t, cursor, pop);
    while (k < e->end) {
        entry *child = t->levels[k++];
        paint_clipped(t, child, child->layer->parent_clip);
    }
    copy_commands(t, pop, end);
}

int sb_order_layers(sb_layout *layout) {
    if (!layout->layers) return 0;
    sb_view *v = layout->arena.view;
    sb_arena temp = {.view = v};
    size_t n = 0;
    for (sb_layer *p = layout->layers; p; p = p->next) ++n;
    if (n > layout->count || n >= SIZE_MAX / sizeof(entry) ||
        layout->count > SIZE_MAX / sizeof(clip_pair))
        return sb_fail(v, "paint order too large");
    int result = -1;
    traversal t = {.layout = layout};
    entry *root = sb_alloc(&temp, (n + 1) * sizeof(entry));
    t.clips = sb_alloc(&temp, layout->count * sizeof(*t.clips));
    t.levels = sb_alloc(&temp, n * sizeof(*t.levels));
    if (!root || !t.clips || !t.levels) goto done;
    sb_layer canvas = {.after = layout->count, .parent_clip = SIZE_MAX};
    root->layer = &canvas;
    size_t i = 0;
    for (sb_layer *p = layout->layers; p; p = p->next) root[++i].layer = p;
    qsort(root + 1, n, sizeof(entry), by_start);
    if (index_ranges(&t, root, n)) goto invalid;
    size_t total = layout->count;
    for (i = 0; i < n; ++i) {
        entry *e = t.levels[i] = root + i + 1;
        for (size_t clip = e->layer->parent_clip; clip != e->scope->clip; clip = t.clips[clip].parent) {
            if (clip == SIZE_MAX) goto invalid;
            if (layout->commands[clip].overflow_visible) continue;
            if (total > SIZE_MAX / sizeof(size_t) - 2 || total + 2 > v->limits.commands) {
                sb_fail(v, "paint command limit exceeded");
                goto done;
            }
            ++e->extra;
            total += 2;
        }
    }
    qsort(t.levels, n, sizeof(*t.levels), by_level);
    for (i = 0; i < n; ++i) {
        entry *scope = t.levels[i]->scope;
        if (!scope->end) scope->begin = i;
        scope->end = i + 1;
    }
    layout->paint_order = sb_alloc(&layout->arena, total * sizeof(size_t));
    if (!layout->paint_order) goto done;
    paint_entry(&t, root);
    if (t.used != total) goto invalid;
    layout->paint_count = total;
    result = 0;
    goto done;
invalid:
    sb_fail(v, "invalid layer bounds");
done:
    sb_release(&temp);
    return result;
}
