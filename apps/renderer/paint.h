#ifndef SB_RENDERER_PAINT_H
#define SB_RENDERER_PAINT_H
#include "wire.h"

/* One allowance covers both initial styling and viewport-dependent restyling. */
enum { RENDER_STYLE_WORK = 8 * 1024 * 1024 };
/* One unit per visible logical pixel plus a fixed cost per command. */
enum { RENDER_PAINT_WORK = 64 * 1024 * 1024 };

/* The caller supplies request->length bytes. Returns malloc-owned packed
 * pixels for WIRE_FRAME, or NULL with a WIRE_REJECT reply on failure. */
uint32_t *render_paint(const wire_header *request, const unsigned char *html, wire_header *reply);
/* The optional callback runs synchronously before allocation and after
 * load, layout, paint and packing, and periodically during matching and painting.
 * Cancellation discards the entire frame. */
uint32_t *render_paint_cancelable(const wire_header *request, const unsigned char *html,
                                  wire_header *reply, bool (*cancelled)(void *), void *context);
#endif
