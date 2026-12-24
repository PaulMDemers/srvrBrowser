#include "core/internal.h"
#include "srvrui/paint_internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { unsigned calls, stop; } counter;
static bool cancelled(void *context) {
    counter *c = context;
    return ++c->calls == c->stop;
}
static void same_rect(struct desk_rect a, struct desk_rect b) {
    assert(a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h);
}

/* A 10 x 10 host clip, a 6 x 5 layer, then a 2 x 4 intersection.
 * The offscreen fill and marker only pay the traversal cost. */
static void clipped(unsigned density) {
    sb_command commands[] = {
        {.op = SB_PUSH_CLIP, .x = 5, .y = 8, .w = 6, .h = 5},
        {.op = SB_FILL, .w = 20, .h = 20, .color = 0x102030},
        {.op = SB_PUSH_CLIP, .x = 9, .y = 9, .w = 12, .h = 12},
        {.op = SB_FILL, .w = 20, .h = 20, .color = 0x405060},
        {.op = SB_FILL, .x = 100, .w = 20, .h = 20},
        {.op = SB_POP_CLIP}, {.op = SB_POP_CLIP},
        {.op = SB_MARKER, .w = 20, .h = 20}
    };
    const size_t n = sizeof commands / sizeof commands[0];
    sb_view view = {.layout = {.commands = commands, .count = n, .width = 20}};
    const struct desk_rect frame = {2, 3, 20, 16}, clip = {5, 5, 10, 10};
    const uint64_t cost = 100 + 30 + 8 + n * SB_PAINT_COMMAND;
    uint32_t expected[48 * 52], actual[48 * 52];
    memset(expected, 0x77, sizeof expected);
    memset(actual, 0x77, sizeof actual);
    struct desk_canvas a, b;
    assert(!desk_canvas_init_scaled(&a, expected, 24, 24, 52, density));
    assert(!desk_canvas_init_scaled(&b, actual, 24, 24, 52, density));
    desk_clip(&a, clip);
    desk_clip(&b, clip);
    assert(!sb_srvrui_paint(&view, &a, frame, 4));
    assert(expected[(8 * 52 + 11) * density] == 0x405060);
    sb_paint_budget budget = {.remaining = 99};
    assert(sb_srvrui_paint_budgeted(&view, &b, frame, 4, &budget) == -1);
    same_rect(b.clip, clip);
    assert(actual[(5 * 52 + 5) * density] == 0x77777777);

    /* Cancel exactly at the end of the nested fill charge. Its pixels
     * must still be those of the outer fill when the callback fires. */
    counter c = {.stop = 1};
    budget = (sb_paint_budget){.remaining = cost, .until_poll = 138 + 4 * SB_PAINT_COMMAND,
                               .cancelled = cancelled, .context = &c};
    assert(sb_srvrui_paint_budgeted(&view, &b, frame, 4, &budget) == -1);
    assert(c.calls == 1 && actual[(8 * 52 + 11) * density] == 0x102030);
    same_rect(b.clip, clip);
    budget = (sb_paint_budget){.remaining = cost - 1};
    assert(sb_srvrui_paint_budgeted(&view, &b, frame, 4, &budget) == -1);
    same_rect(b.clip, clip);
    budget = (sb_paint_budget){.remaining = cost};
    assert(!sb_srvrui_paint_budgeted(&view, &b, frame, 4, &budget) && !budget.remaining);
    same_rect(b.clip, clip);
    assert(!memcmp(expected, actual, sizeof actual));
}

static void traversal(void) {
    const size_t n = 2 * SB_PAINT_POLL / SB_PAINT_COMMAND;
    sb_command *commands = calloc(n, sizeof *commands);
    assert(commands);
    for (size_t i = 0; i < n; ++i) commands[i].op = SB_MARKER;
    sb_view view = {.layout = {.width = 1, .commands = commands, .count = n}};
    struct desk_canvas canvas;
    uint32_t pixel;
    assert(!desk_canvas_init(&canvas, &pixel, 1, 1, 1));
    counter c = {0};
    sb_paint_budget budget = {.remaining = 1 + 2 * SB_PAINT_POLL, .until_poll = SB_PAINT_POLL,
                              .cancelled = cancelled, .context = &c};
    assert(!sb_srvrui_paint_budgeted(&view, &canvas, canvas.clip, 0, &budget));
    assert(c.calls == 2 && !budget.remaining && budget.until_poll == SB_PAINT_POLL - 1);
    free(commands);
}

/* A single embedding canvas can span more than one polling interval. */
static void large_background(void) {
    enum { W = 2048, H = 1025 };
    const struct desk_rect frame = {0, 0, W, H};
    struct desk_canvas canvas;
    uint32_t *pixels = calloc(W * H, sizeof *pixels);
    assert(pixels && !desk_canvas_init(&canvas, pixels, W, H, W));
    sb_view view = {.layout = {.width = W}};
    counter c = {.stop = 2};
    sb_paint_budget budget = {.remaining = W * H, .cancelled = cancelled, .context = &c};
    assert(sb_srvrui_paint_budgeted(&view, &canvas, frame, 0, &budget) == -1);
    assert(c.calls == 2 && !pixels[0] && !pixels[W * H - 1]);
    same_rect(canvas.clip, frame);
    budget = (sb_paint_budget){.remaining = W * H};
    assert(!sb_srvrui_paint_budgeted(&view, &canvas, frame, 0, &budget));
    assert(!budget.remaining && budget.until_poll == SB_PAINT_POLL - W);
    assert(pixels[0] == 0xffffff && pixels[W * H - 1] == 0xffffff);
    free(pixels);
}

/* A half-pixel strip rounds to zero logical width, but covers one
 * physical column on a 2x canvas. Charge its three pixels before painting. */
static void fractional_strip(void) {
    sb_command command = {.op = SB_FILL, .x = 1, .w = 0, .h = 2, .color = 0x008800,
                          .edges = {.left = -32, .bottom = -32}};
    sb_view view = {.layout = {.commands = &command, .count = 1, .width = 2}};
    uint32_t pixels[16] = {0};
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, 2, 2, 4, 2));
    sb_paint_budget budget = {.remaining = 4 + SB_PAINT_COMMAND};
    assert(sb_srvrui_paint_budgeted(&view, &canvas, canvas.clip, 0, &budget) == -1);
    assert(pixels[1] == 0xffffff);
    budget.remaining = 4 + SB_PAINT_COMMAND + 1;
    assert(!sb_srvrui_paint_budgeted(&view, &canvas, canvas.clip, 0, &budget));
    assert(!budget.remaining);
    for (int i = 0; i < 16; ++i)
        assert(pixels[i] == (i % 4 == 1 && i < 12 ? 0x008800 : 0xffffff));
}
int main(void) {
    fractional_strip();
    clipped(1);
    clipped(2);
    traversal();
    large_background();
    puts("paint budget checks passed");
    return 0;
}
