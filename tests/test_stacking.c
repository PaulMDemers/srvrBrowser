#include "core/internal.h"
#include <assert.h>
#include <stdio.h>

/* Layers arrive out of order. The parent clip encloses normal content, two
 * inner layers, and is itself a layer among root siblings. */
static void ordering(void) {
    sb_view v = {0};
    v.limits = sb_default_limits();
    sb_command commands[26] = {0};
    const size_t pushes[] = {0, 2, 4, 8, 13, 16, 19, 22};
    const size_t pops[] = {6, 10, 11, 15, 18, 21, 24, 25};
    for (size_t i = 0; i < 26; ++i)
        commands[i].op = SB_FILL;
    for (size_t i = 0; i < sizeof(pushes) / sizeof(pushes[0]); ++i) {
        commands[pushes[i]].op = SB_PUSH_CLIP;
        commands[pops[i]].op = SB_POP_CLIP;
    }
    sb_layer layers[] = {{.first = 19, .after = 22, .parent_clip = 0, .z = 2},
                         {.first = 4, .after = 7, .parent_clip = 2, .z = 1},
                         {.first = 16, .after = 19, .parent_clip = 0, .z = 0},
                         {.first = 22, .after = 25, .parent_clip = 0, .z = 2},
                         {.first = 8, .after = 11, .parent_clip = 2, .z = -3},
                         {.first = 2, .after = 12, .parent_clip = 0, .z = 2},
                         {.first = 13, .after = 16, .parent_clip = 0, .z = -1}};
    for (size_t i = 0; i + 1 < sizeof(layers) / sizeof(layers[0]); ++i)
        layers[i].next = &layers[i + 1];
    sb_layout layout = {.arena.view = &v, .commands = commands, .count = 26, .layers = layers};
    assert(sb_order_layers(&layout) == 0);
    const size_t expected[] = {0, 13, 14, 15, 1, 12, 16, 17, 18, 2,  8,  9,  10,
                               3, 7,  4,  5,  6, 11, 19, 20, 21, 22, 23, 24, 25};
    bool seen[26] = {0};
    int depth = 0;
    for (size_t i = 0; i < layout.count; ++i) {
        size_t n = layout.paint_order[i];
        assert(n == expected[i] && n < 26 && !seen[n]);
        seen[n] = true;
        if (commands[n].op == SB_PUSH_CLIP)
            ++depth;
        if (commands[n].op == SB_POP_CLIP) {
            --depth;
            assert(depth >= 0);
        }
    }
    assert(depth == 0);
    sb_release(&layout.arena);
    assert(v.used == 0);
}
static void invalid(size_t first, size_t after, size_t parent, int second, int unclosed) {
    sb_view v = {0};
    v.limits = sb_default_limits();
    sb_command commands[8] = {0};
    commands[0].op = SB_PUSH_CLIP;
    commands[7].op = unclosed ? SB_FILL : SB_POP_CLIP;
    sb_layer layers[2] = {{.first = first, .after = after, .parent_clip = parent, .z = 1},
                          {.first = 3, .after = 5, .parent_clip = 0, .z = 0}};
    if (second)
        layers[0].next = &layers[1];
    sb_layout layout = {.arena.view = &v, .commands = commands, .count = 8, .layers = layers};
    assert(sb_order_layers(&layout) == -1 && v.error);
    sb_release(&layout.arena);
    assert(v.used == 0);
}
/* A promoted layer must re-enter the inner clip without redrawing the
 * parent's fill. Raw commands remain available for selection and geometry. */
static void replay(void) {
    sb_view v = {0};
    v.limits = sb_default_limits();
    sb_command commands[] = {{.op = SB_PUSH_CLIP}, {.op = SB_FILL}, {.op = SB_PUSH_CLIP},
                             {.op = SB_FILL}, {.op = SB_POP_CLIP}, {.op = SB_POP_CLIP}};
    sb_layer negative = {.first = 3, .after = 4, .parent_clip = 2, .z = -1};
    sb_layer parent = {.first = 1, .after = 5, .parent_clip = 0, .auto_z = true, .next = &negative};
    sb_layout l = {.arena.view = &v, .commands = commands, .count = 6, .layers = &parent};
    const size_t order[] = {0, 2, 3, 4, 1, 2, 4, 5};
    v.limits.commands = 8;
    assert(!sb_order_layers(&l) && sb_paint_limit(&l) == 8);
    for (size_t i = 0; i < 8; ++i) assert(sb_paint_at(&l, i) == commands + order[i]);
    sb_release(&l.arena);
    assert(!v.used);
    v.limits.commands = 7;
    l = (sb_layout){.arena.view = &v, .commands = commands, .count = 6, .layers = &parent};
    assert(sb_order_layers(&l) == -1 && v.error && !v.used);
}
static void failures(void) {
    invalid(0, 2, 0, 0, 0); /* starts outside the clip's contents */
    invalid(2, 2, 0, 0, 0); /* empty range */
    invalid(2, 9, 0, 0, 0); /* crosses clip end */
    invalid(2, 4, 1, 0, 0); /* parent is not a clip */
    invalid(2, 4, 0, 0, 1); /* parent clip has no closing command */
    invalid(2, 5, 0, 1, 0); /* overlapping siblings */
    {
        sb_view bad_view = {0};
        bad_view.limits = sb_default_limits();
        sb_command nested[] = {{.op = SB_PUSH_CLIP},
                               {.op = SB_PUSH_CLIP},
                               {.op = SB_FILL},
                               {.op = SB_POP_CLIP},
                               {.op = SB_POP_CLIP}};
        sb_layer partial = {.first = 1, .after = 3, .parent_clip = 0, .z = 1};
        sb_layout bad = {
            .arena.view = &bad_view, .commands = nested, .count = 5, .layers = &partial};
        assert(sb_order_layers(&bad) == -1 && bad_view.error);
        sb_release(&bad.arena);
        assert(bad_view.used == 0);
    }
    sb_view v = {0};
    v.limits = sb_default_limits();
    sb_command commands[4] = {
        {.op = SB_PUSH_CLIP}, {.op = SB_FILL}, {.op = SB_FILL}, {.op = SB_POP_CLIP}};
    sb_layout empty = {.arena.view = &v, .commands = commands, .count = 4};
    assert(sb_order_layers(&empty) == 0 && !empty.paint_order && v.used == 0);
    sb_release(&empty.arena);
    sb_layer layer = {.first = 1, .after = 2, .parent_clip = 0, .z = 1};
    sb_layout limited = {.arena.view = &v, .commands = commands, .count = 4, .layers = &layer};
    v.limits.memory_bytes = 1;
    assert(sb_order_layers(&limited) == -1 && v.error);
    sb_release(&limited.arena);
    assert(v.used == 0);
    /* Only one allocation chunk fits. Temporary indexing must be released
     * when the permanent paint order cannot be allocated. */
    v.error = NULL;
    v.limits = sb_default_limits();
    sb_arena probe = {.view = &v};
    assert(sb_alloc(&probe, sizeof(size_t) * 4));
    size_t order_budget = v.used;
    sb_release(&probe);
    assert(v.used == 0);
    v.limits.memory_bytes = order_budget;
    limited = (sb_layout){.arena.view = &v, .commands = commands, .count = 4, .layers = &layer};
    assert(sb_order_layers(&limited) == -1 && v.error && !limited.paint_order && !v.used);
    sb_release(&limited.arena);
    assert(v.used == 0);
}
int main(void) {
    ordering();
    replay();
    failures();
    puts("Stacking tests passed");
    return 0;
}
