#define _POSIX_C_SOURCE 200809L
#include "renderer_xpc_admission.h"
#include "renderer_css_work.h"
#include "client.h"
#include "run.h"
#include "wire.h"
#include "test_ids.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include <xpc/xpc.h>

enum { PENDING_ID = 6101, REPLACEMENT_ID = 6102, BUSY_ID = 6103 };
static const char html[] = "<style>html{background-color:#123456}</style><p>Admission</p>";
typedef struct { uint64_t active, pending, started, aborted, reached; pid_t pid; } service_state;
static uint64_t now_ms(void) {
    struct timespec now;
    assert(!clock_gettime(CLOCK_MONOTONIC, &now));
    return (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
}
static service_state control(uint32_t id) {
    wire_header header = {.kind = WIRE_RENDER, .id = id, .width = 32, .height = 32,
                          .length = sizeof html - 1};
    unsigned char bytes[WIRE_HEADER];
    wire_encode(bytes, &header);
    xpc_object_t request = xpc_dictionary_create(NULL, NULL, 0);
    assert(request);
    xpc_dictionary_set_data(request, "header", bytes, sizeof bytes);
    xpc_dictionary_set_data(request, "body", html, sizeof html - 1);
    pid_t pid = 0;
    int status = -1;
    xpc_object_t reply = render_xpc_exchange(request, 3000, &pid, &status);
    assert(reply && status == RENDER_OK && xpc_get_type(reply) == XPC_TYPE_DICTIONARY &&
           pid > 0 && pid != getpid() && xpc_dictionary_get_count(reply) == 5);
    const char *keys[] = {"active", "pending", "started", "aborted", "reached"};
    for (size_t i = 0; i < 5; ++i) {
        xpc_object_t value = xpc_dictionary_get_value(reply, keys[i]);
        assert(value && xpc_get_type(value) == XPC_TYPE_UINT64);
    }
    service_state state = {xpc_dictionary_get_uint64(reply, "active"),
                           xpc_dictionary_get_uint64(reply, "pending"),
                           xpc_dictionary_get_uint64(reply, "started"),
                           xpc_dictionary_get_uint64(reply, "aborted"),
                           xpc_dictionary_get_uint64(reply, "reached"), pid};
    xpc_release(reply);
    xpc_release(request);
    return state;
}
static service_state wait_state(uint64_t active, uint64_t pending, pid_t pid) {
    uint64_t deadline = now_ms() + 5000;
    do {
        service_state state = control(RENDER_TEST_STATUS);
        assert(!pid || state.pid == pid);
        if (state.active == active && state.pending == pending) return state;
        struct timespec delay = {0, 5000000};
        nanosleep(&delay, NULL);
    } while (now_ms() < deadline);
    assert(!"XPC admission state timed out");
    return (service_state){0};
}
static service_state wait_gate(uint64_t active, pid_t pid) {
    uint64_t deadline = now_ms() + 5000;
    do {
        service_state state = control(RENDER_TEST_STATUS);
        assert(state.pid == pid && state.active == active);
        if (state.reached == 1) return state;
        assert(state.reached == 0);
        struct timespec delay = {0, 5000000};
        nanosleep(&delay, NULL);
    } while (now_ms() < deadline);
    assert(!"XPC render did not reach the gate");
    return (service_state){0};
}
typedef struct {
    uint32_t id, width, height;
    int cancel_fd, status;
    render_frame frame;
    const void *bytes;
    size_t length;
} job;
static void *run_job(void *argument) {
    job *item = argument;
    const void *bytes = item->bytes ? item->bytes : html;
    size_t length = item->bytes ? item->length : sizeof html - 1;
    uint32_t width = item->width ? item->width : 32;
    uint32_t height = item->height ? item->height : 32;
    item->status = render_xpc_run_cancelable(bytes, length, item->id, width, height, 0,
                                              7000, item->cancel_fd, &item->frame);
    return NULL;
}
static void exact_frame(const render_frame *frame, uint32_t id) {
    assert(frame->pixels && frame->id == id && frame->width == 32 && frame->height == 32);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, sizeof html - 1) && !sb_view_layout(view, 32));
    uint32_t pixels[32 * 32] = {0};
    struct desk_canvas canvas;
    assert(!desk_canvas_init(&canvas, pixels, 32, 32, 32));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, 32, 32}, 0));
    assert(frame->document_height == (uint32_t)sb_view_height(view) &&
           !memcmp(frame->pixels, pixels, sizeof pixels));
    sb_view_destroy(view);
}
static service_state cancel_active(service_state before, uint32_t gate, const void *bytes,
                                   size_t length, uint32_t width, uint32_t height,
                                   uint32_t queued_id) {
    int active_cancel[2];
    assert(!pipe(active_cancel));
    job aborted = {.id = gate, .cancel_fd = active_cancel[0], .bytes = bytes,
                   .length = length, .width = width, .height = height};
    pthread_t aborted_thread;
    assert(!pthread_create(&aborted_thread, NULL, run_job, &aborted));
    service_state state = wait_state(aborted.id, 0, before.pid);
    assert(state.started == before.started + 1 && state.aborted == before.aborted);
    state = wait_gate(aborted.id, before.pid);
    assert(state.started == before.started + 1 && state.aborted == before.aborted);
    job queued = {.id = queued_id, .cancel_fd = -1};
    pthread_t queued_thread;
    assert(!pthread_create(&queued_thread, NULL, run_job, &queued));
    state = wait_state(aborted.id, queued.id, before.pid);
    assert(state.started == before.started + 1 && state.aborted == before.aborted);
    assert(write(active_cancel[1], "x", 1) == 1);
    assert(!pthread_join(aborted_thread, NULL) && aborted.status == RENDER_CANCELLED &&
           !aborted.frame.pixels);
    close(active_cancel[0]);
    close(active_cancel[1]);
    assert(!pthread_join(queued_thread, NULL) && queued.status == RENDER_OK);
    exact_frame(&queued.frame, queued.id);
    state = wait_state(0, 0, before.pid);
    assert(state.started == before.started + 2 && state.aborted == before.aborted + 1);
    render_frame_dispose(&queued.frame);
    return state;
}
void renderer_xpc_admission(void (*while_full)(void *), void *context) {
    render_frame prior = {0};
    assert(render_xpc_run(html, sizeof html - 1, 6100, 32, 32, 0, 5000, &prior) == RENDER_OK);
    exact_frame(&prior, 6100);
    render_frame saved = prior;
    uint32_t pixels[32 * 32]; memcpy(pixels, prior.pixels, sizeof pixels);
    service_state baseline = wait_state(0, 0, 0);
    job active = {.id = RENDER_TEST_GATE, .cancel_fd = -1};
    pthread_t active_thread;
    assert(!pthread_create(&active_thread, NULL, run_job, &active));
    service_state state = wait_state(active.id, 0, baseline.pid);
    assert(state.started == baseline.started + 1);
    state = wait_gate(active.id, baseline.pid);
    assert(state.started == baseline.started + 1);
    int cancel_pipe[2]; assert(!pipe(cancel_pipe));
    job pending = {.id = PENDING_ID, .cancel_fd = cancel_pipe[0]};
    pthread_t pending_thread;
    assert(!pthread_create(&pending_thread, NULL, run_job, &pending));
    state = wait_state(active.id, pending.id, baseline.pid);
    assert(state.started == baseline.started + 1);
    assert(render_xpc_run(html, sizeof html - 1, BUSY_ID, 32, 32, 0, 3000, &prior) == RENDER_BUSY);
    assert(prior.pixels == saved.pixels && prior.id == saved.id && prior.width == saved.width &&
           prior.height == saved.height && prior.scroll == saved.scroll &&
           prior.document_height == saved.document_height && !memcmp(prior.pixels, pixels, sizeof pixels));
    if (while_full) while_full(context);
    assert(write(cancel_pipe[1], "x", 1) == 1);
    assert(!pthread_join(pending_thread, NULL) && pending.status == RENDER_CANCELLED && !pending.frame.pixels);
    close(cancel_pipe[0]); close(cancel_pipe[1]);
    state = wait_state(active.id, 0, baseline.pid);
    assert(state.started == baseline.started + 1);
    job replacement = {.id = REPLACEMENT_ID, .cancel_fd = -1};
    pthread_t replacement_thread;
    assert(!pthread_create(&replacement_thread, NULL, run_job, &replacement));
    state = wait_state(active.id, replacement.id, baseline.pid);
    assert(state.started == baseline.started + 1);
    state = control(RENDER_TEST_RELEASE);
    assert(state.pid == baseline.pid && state.active == active.id &&
           state.pending == replacement.id && state.started == baseline.started + 1);
    assert(!pthread_join(active_thread, NULL) && active.status == RENDER_OK);
    assert(!pthread_join(replacement_thread, NULL) && replacement.status == RENDER_OK);
    exact_frame(&active.frame, active.id);
    exact_frame(&replacement.frame, replacement.id);
    state = wait_state(0, 0, baseline.pid);
    assert(state.started == baseline.started + 2 && state.aborted == baseline.aborted);
    assert(render_xpc_run(html, sizeof html - 1, 6104, 32, 32, 0, 5000, &prior) == RENDER_OK);
    exact_frame(&prior, 6104);
    service_state next = wait_state(0, 0, baseline.pid);
    assert(next.aborted == baseline.aborted);
    size_t css_length = 0;
    unsigned char *css_page = renderer_css_page(&css_length);
    assert(css_page && css_length);
    next = cancel_active(next, RENDER_TEST_GATE, css_page, css_length, 32, 32, 6105);
    free(css_page);

    /* With no CSS polls, check six occurs at the third paint-work poll. */
    static const char paint_page[] =
        "<style>body{height:768px;position:relative}"
        "div{position:absolute;left:0px;top:0;width:1024px;height:768px;"
        "background-color:#204060}</style><body>"
        "<div></div><div></div><div></div><div></div><div></div></body>";
    (void)cancel_active(next, RENDER_TEST_PAINT_GATE, paint_page, sizeof paint_page - 1,
                        1024, 768, 6106);
    render_frame_dispose(&prior);
    render_frame_dispose(&active.frame);
    render_frame_dispose(&replacement.frame);
}
