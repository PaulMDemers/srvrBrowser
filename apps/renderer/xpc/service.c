#include "../paint.h"
#include "../wire.h"
#include <dispatch/dispatch.h>
#ifdef RENDER_TEST_MARKER
#include "test_ids.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#endif
#include <stdatomic.h>
#include <stdlib.h>
#include <xpc/xpc.h>

/* Requests have exactly two data values. Validate both before allowing the
 * renderer to allocate a canvas or inspect the supplied HTML. */
static bool valid_request(xpc_object_t message, wire_header *request,
                          const unsigned char **body) {
    if (xpc_dictionary_get_count(message) != 2) return false;
    xpc_object_t header = xpc_dictionary_get_value(message, "header");
    xpc_object_t data = xpc_dictionary_get_value(message, "body");
    if (!header || !data || xpc_get_type(header) != XPC_TYPE_DATA ||
        xpc_get_type(data) != XPC_TYPE_DATA || xpc_data_get_length(header) != WIRE_HEADER)
        return false;
    const unsigned char *encoded = xpc_data_get_bytes_ptr(header);
    if (!encoded || !wire_decode(encoded, request) || !wire_request_valid(request) ||
        xpc_data_get_length(data) != request->length) return false;
    *body = xpc_data_get_bytes_ptr(data);
    return *body != NULL;
}

/* All admission state belongs to the coordinator queue. The worker retains
 * its job until its completion has returned to that queue. */
typedef struct job {
    xpc_connection_t peer;
    xpc_object_t event;
    xpc_object_t reply;
    wire_header request;
    const unsigned char *body;
    atomic_bool disconnected;
#ifdef RENDER_TEST_MARKER
    dispatch_semaphore_t gate;
    unsigned checks;
    atomic_bool gate_reached;
    bool observed;
#endif
} job;

static dispatch_queue_t serial, painter;
static job *active, *pending;
#ifdef RENDER_TEST_MARKER
static uint64_t started, aborted;
#endif

static void free_job(job *item) {
#ifdef RENDER_TEST_MARKER
    if (item->gate) dispatch_release(item->gate);
#endif
    xpc_release(item->reply);
    xpc_release(item->event);
    xpc_release(item->peer);
    free(item);
}

static void discard_pending_for_peer(xpc_connection_t peer) {
    if (pending && pending->peer == peer) {
        free_job(pending);
        pending = NULL;
    }
}

static void publish_job(job *item, const wire_header *response, const uint32_t *pixels) {
    if (!wire_reply_valid(response, &item->request) ||
        (response->kind == WIRE_FRAME && !pixels) ||
        (response->kind == WIRE_REJECT && pixels)) {
        xpc_dictionary_set_bool(item->reply, "invalid", true);
    } else {
        unsigned char header[WIRE_HEADER];
        wire_encode(header, response);
        xpc_dictionary_set_data(item->reply, "header", header, sizeof header);
        if (response->kind == WIRE_FRAME)
            xpc_dictionary_set_data(item->reply, "body", pixels, response->length);
    }
    xpc_connection_send_message(item->peer, item->reply);
}

static void start_job(job *item);

/* Runs only on the coordinator, which owns the admission state. */
static void complete_job(job *item, const wire_header *response, uint32_t *pixels,
                         bool cancel_peer) {
#ifdef RENDER_TEST_MARKER
    if (item->observed) ++aborted;
#endif
    if (!atomic_load(&item->disconnected)) {
        if (cancel_peer) {
            discard_pending_for_peer(item->peer);
            xpc_connection_cancel(item->peer);
        } else {
            publish_job(item, response, pixels);
        }
    }
    free(pixels);
    active = NULL;
    free_job(item);
    if (pending) {
        job *next = pending;
        pending = NULL;
        start_job(next);
    }
}

/* The callback runs on the worker; only the disconnect flag is shared. */
static bool job_cancelled(void *context) {
    job *item = context;
#ifdef RENDER_TEST_MARKER
    ++item->checks;
    /* The small layer fixture has no CSS polls. Checks 1 through 3
     * precede painting, so check 6 is its third in-paint checkpoint. */
    unsigned stop = item->request.id == RENDER_TEST_PAINT_GATE ? 6 : 2;
    if (item->gate && item->checks == stop) {
        atomic_store(&item->gate_reached, true);
        dispatch_semaphore_wait(item->gate, dispatch_time(DISPATCH_TIME_NOW, 8 * NSEC_PER_SEC));
    }
#endif
    bool cancelled = atomic_load(&item->disconnected);
#ifdef RENDER_TEST_MARKER
    if (cancelled) item->observed = true;
#endif
    return cancelled;
}

/* Runs only on the paint queue; it does not touch admission state. */
static void paint_job(job *item) {
    wire_header response = {0};
    uint32_t *pixels = NULL;
    bool cancel_peer = false;
#ifdef RENDER_TEST_MARKER
    if (item->request.id == RENDER_TEST_STALL) {
        sleep(1);
        usleep(300000);
    }
    if (item->request.id == RENDER_TEST_DELAY) usleep(200000);
    if (item->request.id == RENDER_TEST_DISCONNECT) cancel_peer = true;
#endif
    if (!cancel_peer)
        pixels = render_paint_cancelable(&item->request, item->body, &response,
                                         job_cancelled, item);
    dispatch_async(serial, ^{
        complete_job(item, &response, pixels, cancel_peer);
    });
}

static void start_job(job *item) {
    active = item;
#ifdef RENDER_TEST_MARKER
    ++started;
#endif
    dispatch_async(painter, ^{
        paint_job(item);
    });
}

static void handle(xpc_connection_t peer, xpc_object_t event) {
    xpc_type_t type = xpc_get_type(event);
    if (type == XPC_TYPE_ERROR) {
        if (event == XPC_ERROR_CONNECTION_INVALID || event == XPC_ERROR_TERMINATION_IMMINENT) {
            if (active && active->peer == peer) {
                atomic_store(&active->disconnected, true);
#ifdef RENDER_TEST_MARKER
                if (active->gate) dispatch_semaphore_signal(active->gate);
#endif
            }
            discard_pending_for_peer(peer);
        }
        return;
    }
    if (type != XPC_TYPE_DICTIONARY) return;
    xpc_object_t reply = xpc_dictionary_create_reply(event);
    if (!reply) return;
    wire_header request;
    const unsigned char *body;
    if (!valid_request(event, &request, &body)) {
        xpc_dictionary_set_bool(reply, "invalid", true);
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
        return;
    }
#ifdef RENDER_TEST_MARKER
    if (request.id == RENDER_TEST_STATUS || request.id == RENDER_TEST_RELEASE) {
        if (request.id == RENDER_TEST_RELEASE && active && active->gate)
            dispatch_semaphore_signal(active->gate);
        xpc_dictionary_set_uint64(reply, "active", active ? active->request.id : 0);
        xpc_dictionary_set_uint64(reply, "pending", pending ? pending->request.id : 0);
        xpc_dictionary_set_uint64(reply, "started", started);
        xpc_dictionary_set_uint64(reply, "aborted", aborted);
        xpc_dictionary_set_uint64(reply, "reached",
                                  active && atomic_load(&active->gate_reached) ? 1 : 0);
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
        return;
    }
#endif
    if (active && pending) {
        wire_header reject = request;
        reject.kind = WIRE_REJECT;
        reject.length = 0;
        reject.document_height = 0;
        unsigned char header[WIRE_HEADER];
        wire_encode(header, &reject);
        xpc_dictionary_set_data(reply, "header", header, sizeof header);
        xpc_dictionary_set_bool(reply, "busy", true);
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
        return;
    }
    job *item = calloc(1, sizeof *item);
    if (!item) {
        xpc_dictionary_set_bool(reply, "invalid", true);
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
        return;
    }
    atomic_init(&item->disconnected, false);
#ifdef RENDER_TEST_MARKER
    atomic_init(&item->gate_reached, false);
#endif
    item->peer = xpc_retain(peer);
    item->event = xpc_retain(event);
    item->reply = reply;
    item->request = request;
    item->body = body;
#ifdef RENDER_TEST_MARKER
    if (request.id == RENDER_TEST_GATE || request.id == RENDER_TEST_PAINT_GATE) {
        item->gate = dispatch_semaphore_create(0);
        if (!item->gate) {
            xpc_dictionary_set_bool(reply, "invalid", true);
            xpc_connection_send_message(peer, reply);
            free_job(item);
            return;
        }
    }
#endif
    if (active) pending = item;
    else start_job(item);
}

static void accept_connection(xpc_connection_t peer) {
    xpc_connection_set_event_handler(peer, ^(xpc_object_t event) {
        /* Synchronize admission explicitly across peer handlers. */
        dispatch_sync(serial, ^{
            handle(peer, event);
        });
    });
    xpc_connection_activate(peer);
}

int main(void) {
#ifdef RENDER_TEST_MARKER
    /* Test service only. The client verifies this exact build-tree marker is
     * readable. Require a denial here before accepting any render request. */
    int marker = open(RENDER_TEST_MARKER, O_RDONLY | O_NONBLOCK | O_NOFOLLOW);
    if (marker >= 0) { close(marker); return 1; }
    if (errno != EACCES && errno != EPERM) return 1;
#endif
    serial = dispatch_queue_create("org.srvr.renderer.coordinator", DISPATCH_QUEUE_SERIAL);
    painter = dispatch_queue_create("org.srvr.renderer.paint", DISPATCH_QUEUE_SERIAL);
    if (!serial || !painter) return 1;
    xpc_main(accept_connection);
}
