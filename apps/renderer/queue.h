#ifndef SB_RENDERER_QUEUE_H
#define SB_RENDERER_QUEUE_H
#include "process.h"
#include <stdbool.h>

typedef struct render_queue render_queue;
typedef struct { unsigned char *bytes; size_t length; } render_source;

/* One submitting thread. Optional wake(context) runs on the worker, outside
 * the queue lock. It may signal the event loop, never destroy the queue.
 * Keep context valid until destroy returns. The single-use child host
 * copies its absolute helper path. The bundled XPC host requires NULL and
 * uses only its own named service. */
render_queue *render_queue_create(const char *executable, int timeout_ms,
                                  void (*wake)(void *context), void *context);

/* Copy bounded input and supersede any job or unread result. Returns
 * RENDER_OK, RENDER_INVALID or RENDER_FAILED. Invalid submissions leave the
 * current work alone. Cancellation silently drops pending work and results. */
int render_queue_submit(render_queue *queue, const void *html, size_t length, uint32_t id,
                        uint32_t width, uint32_t height, uint32_t scroll);
/* Copy an absolute bounded path. File reading and rendering run on the worker;
 * a read failure completes with RENDER_FILE_ERROR. The child receives bytes only. */
int render_queue_submit_file(render_queue *queue, const char *path, uint32_t id,
                             uint32_t width, uint32_t height);
void render_queue_cancel(render_queue *queue);

/* Return true once per available completion and set both id and status.
 * Replace the initialized frame only on RENDER_OK. Safe in wake callbacks. */
bool render_queue_take(render_queue *queue, uint32_t *id, int *status, render_frame *frame);
/* source must be empty on entry, or NULL to discard it. On successful file
 * jobs it receives malloc-owned source bytes along with the matching frame. */
bool render_queue_take_source(render_queue *queue, uint32_t *id, int *status,
                              render_frame *frame, render_source *source);
/* Totals cover completed attempts, including superseded work. Peak bytes
 * is the largest single child peak. XPC has no owned child and reports zeros.
 * Destroy joins and includes cleanup. */
render_usage render_queue_usage(render_queue *queue);
render_usage render_queue_destroy(render_queue *queue);
#endif
