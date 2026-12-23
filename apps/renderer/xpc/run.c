#include "run.h"
#include "client.h"
#include "decode.h"
#include "../wire.h"

int render_xpc_run_cancelable(const void *html, size_t length, uint32_t id, uint32_t width,
                              uint32_t height, uint32_t scroll, int timeout_ms,
                              int cancel_fd, render_frame *frame) {
    if (!html || length > WIRE_MAX_INPUT || !frame) return RENDER_INVALID;
    wire_header request = {.kind = WIRE_RENDER, .id = id, .width = width, .height = height,
                           .scroll = scroll, .length = (uint32_t)length};
    if (!wire_request_valid(&request)) return RENDER_INVALID;
    uint64_t deadline;
    int status = render_xpc_deadline(timeout_ms, cancel_fd, &deadline);
    if (status != RENDER_OK) return status;
    unsigned char header[WIRE_HEADER];
    wire_encode(header, &request);
    xpc_object_t message = xpc_dictionary_create(NULL, NULL, 0);
    if (!message) return RENDER_FAILED;
    xpc_dictionary_set_data(message, "header", header, sizeof header);
    xpc_dictionary_set_data(message, "body", html, length);
    xpc_object_t reply = render_xpc_exchange_until(message, deadline, cancel_fd, NULL, &status);
    xpc_release(message);
    if (!reply) return status;
    render_frame next = {0};
    status = render_xpc_decode(reply, &request, &next);
    xpc_release(reply);
    int check = render_xpc_check(cancel_fd, deadline);
    if (check != RENDER_OK) status = check;
    if (status == RENDER_OK) {
        render_frame_dispose(frame);
        *frame = next;
    } else {
        render_frame_dispose(&next);
    }
    return status;
}

int render_xpc_run(const void *html, size_t length, uint32_t id, uint32_t width,
                   uint32_t height, uint32_t scroll, int timeout_ms, render_frame *frame) {
    return render_xpc_run_cancelable(html, length, id, width, height, scroll,
                                     timeout_ms, -1, frame);
}
