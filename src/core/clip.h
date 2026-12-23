#ifndef SB_CLIP_H
#define SB_CLIP_H

#include "core/internal.h"
#include <stdint.h>

typedef struct { int64_t left, top, right, bottom; } sb_clip_rect;
static inline sb_clip_rect sb_clip_intersect(sb_clip_rect a, sb_clip_rect b) {
    return (sb_clip_rect){a.left > b.left ? a.left : b.left,
                          a.top > b.top ? a.top : b.top,
                          a.right < b.right ? a.right : b.right,
                          a.bottom < b.bottom ? a.bottom : b.bottom};
}
static inline sb_clip_rect sb_clip_bounds(const sb_command *c) {
    if (c->op == SB_PUSH_CLIP && c->overflow_visible)
        return (sb_clip_rect){INT_MIN, INT_MIN, INT_MAX, INT_MAX};
    return (sb_clip_rect){c->x, c->y, (int64_t)c->x + c->w, (int64_t)c->y + c->h};
}
static inline int sb_clip_visible(sb_clip_rect r) {
    return r.left < r.right && r.top < r.bottom;
}
#endif
