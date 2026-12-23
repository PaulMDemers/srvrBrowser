#include "core/internal.h"
#include <stdlib.h>

/* A positioned block moves as one balanced slice, including all its descendants.
 * Resolve inner scopes first so their visual order travels with the parent.
 * Command order validates ranges. Layer sequence breaks z-index ties even
 * when sizing a positioned child had to wait for its container's height. */
static int by_scope(const void *a, const void *b) {
    const sb_layer *x = *(sb_layer *const *)a, *y = *(sb_layer *const *)b;
    if (x->parent_clip != y->parent_clip) return x->parent_clip > y->parent_clip ? -1 : 1;
    return (x->first > y->first) - (x->first < y->first);
}

static int by_depth(const void *a, const void *b) {
    const sb_layer *x = *(sb_layer *const *)a, *y = *(sb_layer *const *)b;
    if (x->z != y->z) return x->z < y->z ? -1 : 1;
    if (x->sequence != y->sequence) return x->sequence < y->sequence ? -1 : 1;
    return (x->first > y->first) - (x->first < y->first);
}

static int order_scope(sb_layout *layout, sb_layer **layers, size_t count, size_t *scratch) {
    size_t clip = layers[0]->parent_clip;
    if (clip >= layout->count || layout->commands[clip].op != SB_PUSH_CLIP) return -1;
    size_t start = clip + 1, end = start, depth = 1, child = 0;
    for (; end < layout->count; ++end) {
        if (child < count && end == layers[child]->after) {
            if (depth != 1) return -1;
            ++child;
        }
        if (child < count && end == layers[child]->first && depth != 1) return -1;
        sb_op op = layout->commands[end].op;
        if (op == SB_PUSH_CLIP) ++depth;
        if (op == SB_POP_CLIP && !--depth) break;
    }
    if (depth || child != count) return -1;
    size_t negative = 0, prev = start;
    for (size_t i = 0; i < count; ++i) {
        const sb_layer *layer = layers[i];
        if (layer->first < prev || layer->after <= layer->first || layer->after > end) return -1;
        if (layer->z < 0) negative += layer->after - layer->first;
        prev = layer->after;
    }
    /* Unpositioned ranges stay in source order between negative and
     * nonnegative layers. Parent background and border precede the clip. */
    size_t *order = layout->paint_order;
    size_t normal = negative;
    prev = start;
    for (size_t i = 0; i < count; ++i) {
        const sb_layer *layer = layers[i];
        while (prev < layer->first) scratch[normal++] = order[prev++];
        prev = layer->after;
    }
    while (prev < end) scratch[normal++] = order[prev++];
    qsort(layers, count, sizeof(*layers), by_depth);
    size_t low = 0;
    for (size_t i = 0; i < count; ++i) {
        const sb_layer *layer = layers[i];
        size_t n = layer->after - layer->first;
        size_t *out = layer->z < 0 ? &low : &normal;
        memcpy(scratch + *out, order + layer->first, n * sizeof(*scratch));
        *out += n;
    }
    memcpy(order + start, scratch, (end - start) * sizeof(*order));
    return 0;
}

int sb_order_layers(sb_layout *layout) {
    if (!layout->layers) return 0;
    sb_view *v = layout->arena.view;
    sb_arena temp = {.view = v};
    size_t n = 0;
    for (sb_layer *p = layout->layers; p; p = p->next) ++n;
    if (n > layout->count || n > SIZE_MAX / sizeof(sb_layer *) ||
        layout->count > SIZE_MAX / sizeof(size_t))
        return sb_fail(v, "paint order too large");
    size_t bytes = layout->count * sizeof(size_t);
    layout->paint_order = sb_alloc(&layout->arena, bytes);
    if (!layout->paint_order) return -1;
    sb_layer **layers = sb_alloc(&temp, n * sizeof(*layers));
    size_t *scratch = sb_alloc(&temp, bytes);
    if (!layers || !scratch) {
        sb_release(&temp);
        return -1;
    }
    for (size_t i = 0; i < layout->count; ++i) layout->paint_order[i] = i;
    size_t i = 0;
    for (sb_layer *p = layout->layers; p; p = p->next) layers[i++] = p;
    qsort(layers, n, sizeof(*layers), by_scope);
    for (size_t first = 0; first < n;) {
        size_t after = first + 1;
        while (after < n && layers[after]->parent_clip == layers[first]->parent_clip) ++after;
        if (order_scope(layout, layers + first, after - first, scratch)) {
            sb_release(&temp);
            return sb_fail(v, "invalid layer bounds");
        }
        first = after;
    }
    sb_release(&temp);
    return 0;
}
