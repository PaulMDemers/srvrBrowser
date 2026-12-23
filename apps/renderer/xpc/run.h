#ifndef SB_RENDERER_XPC_RUN_H
#define SB_RENDERER_XPC_RUN_H
#include "../process.h"

/* Only validated, complete frames replace caller-owned pixels. */
int render_xpc_run(const void *html, size_t length, uint32_t id, uint32_t width,
                   uint32_t height, uint32_t scroll, int timeout_ms, render_frame *frame);
/* The borrowed cancellation descriptor is observed, never read or closed. */
int render_xpc_run_cancelable(const void *html, size_t length, uint32_t id, uint32_t width,
                              uint32_t height, uint32_t scroll, int timeout_ms,
                              int cancel_fd, render_frame *frame);
#endif
