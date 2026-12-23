#ifndef SB_READING_BENCHMARK_H
#define SB_READING_BENCHMARK_H
#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* Report CPU costs for the same width cycle and repaint region for each page.
 * These are observations only, with no pass/fail timing threshold. */
static void benchmark_reading_page(sb_view *v) {
    enum { runs = 200 };
    uint32_t *pixels = malloc(800 * 600 * sizeof(*pixels));
    struct desk_canvas canvas;
    assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, 800, 600, 800, 1));
    assert(!sb_view_layout(v, 800));
    clock_t start = clock();
    for (int i = 0; i < runs; ++i) assert(!sb_view_layout(v, i % 2 ? 800 : 320));
    clock_t mid = clock();
    for (int i = 0; i < runs; ++i)
        assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, 800, 600}, 0));
    clock_t end = clock();
    double us = 1000000.0 / CLOCKS_PER_SEC / runs;
    printf("CPU mean reflow %.1f us, paint %.1f us, peak view %zu bytes\n",
           (mid - start) * us, (end - mid) * us, v->peak_used);
    free(pixels);
}

#endif
