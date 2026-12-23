#define _DARWIN_C_SOURCE
#include "client.h"
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>
#include <stdatomic.h>
#include <stdlib.h>

/* The synchronous caller can time out before the asynchronous reply handler
 * runs. Each owns a reference, including during connection cancellation. */
typedef struct {
    atomic_int owners;
    dispatch_semaphore_t ready;
    xpc_object_t reply;
} exchange;

static void done(exchange *state) {
    if (atomic_fetch_sub(&state->owners, 1) != 1) return;
    if (state->reply) xpc_release(state->reply);
    dispatch_release(state->ready);
    free(state);
}

static int now_ms(uint64_t *out) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) || now.tv_sec < 0 ||
        (uint64_t)now.tv_sec > (UINT64_MAX - 999) / 1000) return -1;
    *out = (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
    return 0;
}

int render_xpc_deadline(int timeout_ms, int cancel_fd, uint64_t *deadline) {
    if (timeout_ms <= 0 || cancel_fd < -1 || !deadline) return RENDER_INVALID;
    if (cancel_fd >= 0) {
        int flags;
        do flags = fcntl(cancel_fd, F_GETFL); while (flags < 0 && errno == EINTR);
        if (flags < 0 || (flags & O_ACCMODE) == O_WRONLY) return RENDER_INVALID;
    }
    uint64_t now;
    if (now_ms(&now) || now > UINT64_MAX - (uint64_t)timeout_ms) return RENDER_FAILED;
    *deadline = now + (uint64_t)timeout_ms;
    return render_xpc_check(cancel_fd, *deadline);
}

int render_xpc_check(int cancel_fd, uint64_t deadline) {
    for (;;) {
        uint64_t now;
        if (now_ms(&now)) return RENDER_FAILED;
        if (now >= deadline) return RENDER_TIMEOUT;
        if (cancel_fd < 0) return RENDER_OK;
        struct pollfd event = {.fd = cancel_fd, .events = POLLIN};
        int result = poll(&event, 1, 0);
        if (result < 0 && errno == EINTR) continue;
        if (result < 0) return RENDER_FAILED;
        if (event.revents & POLLNVAL) return RENDER_INVALID;
        if (event.revents & (POLLIN | POLLHUP)) return RENDER_CANCELLED;
        if (event.revents & POLLERR) return RENDER_FAILED;
        return RENDER_OK;
    }
}

xpc_object_t render_xpc_exchange_until(xpc_object_t request, uint64_t deadline,
                                       int cancel_fd, pid_t *pid, int *status) {
    if (status) *status = RENDER_INVALID;
    if (pid) *pid = 0;
    if (!request || xpc_get_type(request) != XPC_TYPE_DICTIONARY) return NULL;
    int result = render_xpc_check(cancel_fd, deadline);
    if (status) *status = result;
    if (result != RENDER_OK) return NULL;
    if (status) *status = RENDER_FAILED;
    exchange *state = calloc(1, sizeof *state);
    if (!state) return NULL;
    state->ready = dispatch_semaphore_create(0);
    if (!state->ready) { free(state); return NULL; }
    atomic_init(&state->owners, 1);
    xpc_connection_t connection = xpc_connection_create(RENDER_SERVICE, NULL);
    if (!connection) { done(state); return NULL; }
    xpc_connection_set_event_handler(connection, ^(xpc_object_t event) {
        (void)event;
    });
    xpc_connection_activate(connection);
    result = render_xpc_check(cancel_fd, deadline);
    xpc_object_t reply = NULL;
    if (result == RENDER_OK) {
        atomic_fetch_add(&state->owners, 1);
        xpc_connection_send_message_with_reply(connection, request, NULL, ^(xpc_object_t response) {
            if (xpc_get_type(response) == XPC_TYPE_DICTIONARY) state->reply = xpc_retain(response);
            dispatch_semaphore_signal(state->ready);
            done(state);
        });
        for (;;) {
            result = render_xpc_check(cancel_fd, deadline);
            if (result != RENDER_OK) break;
            uint64_t now;
            if (now_ms(&now)) { result = RENDER_FAILED; break; }
            if (now >= deadline) { result = RENDER_TIMEOUT; break; }
            uint64_t remaining = deadline - now;
            uint64_t slice = cancel_fd >= 0 && remaining > 8 ? 8 : remaining;
            if (!dispatch_semaphore_wait(state->ready,
                    dispatch_time(DISPATCH_TIME_NOW, (int64_t)slice * NSEC_PER_MSEC))) {
                result = render_xpc_check(cancel_fd, deadline);
                if (result == RENDER_OK) {
                    if (state->reply) {
                        reply = xpc_retain(state->reply);
                        if (pid) *pid = xpc_connection_get_pid(connection);
                    } else result = RENDER_FAILED;
                }
                break;
            }
        }
    }
    if (status) *status = result;
    xpc_connection_cancel(connection);
    xpc_release(connection);
    done(state);
    return reply;
}

xpc_object_t render_xpc_exchange(xpc_object_t request, int timeout_ms, pid_t *pid,
                                 int *status) {
    if (pid) *pid = 0;
    if (!request || xpc_get_type(request) != XPC_TYPE_DICTIONARY) {
        if (status) *status = RENDER_INVALID;
        return NULL;
    }
    uint64_t deadline;
    int result = render_xpc_deadline(timeout_ms, -1, &deadline);
    if (result != RENDER_OK) {
        if (status) *status = result;
        return NULL;
    }
    return render_xpc_exchange_until(request, deadline, -1, pid, status);
}
