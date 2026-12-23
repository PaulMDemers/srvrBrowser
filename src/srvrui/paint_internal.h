#ifndef SB_PAINT_INTERNAL_H
#define SB_PAINT_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>
#include <srvr_browser/srvrui.h>

enum { SB_PAINT_POLL = 1024 * 1024, SB_PAINT_COMMAND = 256 };
typedef struct {
    uint64_t remaining, until_poll;
    bool (*cancelled)(void *);
    void *context;
} sb_paint_budget;

/* NULL budget is the ordinary unlimited painter. On failure the canvas clip
 * is restored, but pixels may be partial and the caller must discard them. */
int sb_srvrui_paint_budgeted(const sb_view *view, struct desk_canvas *canvas,
                             struct desk_rect frame, int scroll_y, sb_paint_budget *budget);
#endif
