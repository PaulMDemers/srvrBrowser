#ifndef SB_RENDERER_PROCESS_H
#define SB_RENDERER_PROCESS_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t id, width, height, scroll, document_height;
    uint32_t *pixels;
} render_frame;

typedef struct {
    uint64_t spawned, reaped, user_us, system_us, peak_bytes;
} render_usage;

enum { RENDER_OK, RENDER_INVALID, RENDER_FAILED, RENDER_TIMEOUT, RENDER_REJECTED, RENDER_CANCELLED,
       RENDER_FILE_ERROR, RENDER_BUSY };

/* Synchronous test host for trusted input. Pass a fixed absolute helper path,
 * nonempty input, nonzero id, positive timeout and a zero-initialized or
 * previously published frame. Only RENDER_OK replaces the caller's frame.
 * The host owns this child's wait status. Leave SIGCHLD disposition stable
 * and do not reap the child from another thread or signal handler. */
int render_run(const char *executable, const void *html, size_t length, uint32_t id,
               uint32_t width, uint32_t height, uint32_t scroll, int timeout_ms,
               render_frame *frame);
/* Optional cancellation uses a borrowed pipe read end. A byte or writer
 * close cancels the job. The caller drains the signal after return.
 * Pass -1 to disable cancellation. */
int render_run_cancelable(const char *executable, const void *html, size_t length, uint32_t id,
                          uint32_t width, uint32_t height, uint32_t scroll, int timeout_ms,
                          int cancel_fd, render_frame *frame);
/* As above, with optional per-child Darwin wait4 usage. Counters are zeroed
 * even on invalid input or cancellation before spawn. Peak memory is bytes. */
int render_run_measured(const char *executable, const void *html, size_t length, uint32_t id,
                        uint32_t width, uint32_t height, uint32_t scroll, int timeout_ms,
                        int cancel_fd, render_frame *frame, render_usage *usage);
void render_frame_dispose(render_frame *frame);

#endif
