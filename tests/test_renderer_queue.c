#define _POSIX_C_SOURCE 200809L
#include "queue.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>

static uint64_t millis(void) {
    struct timespec now;
    assert(!clock_gettime(CLOCK_MONOTONIC, &now));
    return (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
}
static void pause_ms(long ms) {
    struct timespec delay = {ms / 1000, (ms % 1000) * 1000000};
    while (nanosleep(&delay, &delay) && errno == EINTR) { }
}
static int descriptors(void) {
    int count = 0;
    for (int fd = 0; fd < 1024; ++fd) {
        errno = 0;
        if (fcntl(fd, F_GETFD) != -1 || errno != EBADF) ++count;
    }
    return count;
}
static void take_until(render_queue *queue, uint32_t expected_id, int expected_status,
                       render_frame *frame) {
    uint64_t end = millis() + 10000;
    do {
        uint32_t id;
        int status;
        if (render_queue_take(queue, &id, &status, frame)) {
            assert(id == expected_id && status == expected_status);
            return;
        }
        pause_ms(5);
    } while (millis() < end);
    assert(!"renderer queue timed out");
}
typedef struct {
    render_queue *queue;
    pthread_mutex_t lock;
    atomic_int ready;
    render_frame frame;
    uint32_t id;
    int status;
} wake_state;
static void wake_take(void *context) {
    wake_state *state = context;
    pthread_mutex_lock(&state->lock);
    if (render_queue_take(state->queue, &state->id, &state->status, &state->frame))
        atomic_store(&state->ready, 1);
    pthread_mutex_unlock(&state->lock);
}
static void wait_wake(wake_state *state) {
    uint64_t end = millis() + 10000;
    while (!atomic_load(&state->ready) && millis() < end) pause_ms(5);
    assert(atomic_load(&state->ready));
}
int main(int argc, char **argv) {
    assert(argc == 3 && argv[1][0] == '/' && argv[2][0] == '/');
    int baseline = descriptors();
    render_frame frame = {0};
    render_queue *fault = render_queue_create(argv[2], 10000, NULL, NULL);
    assert(fault);
    assert(render_queue_submit(fault, "ok", 2, 7, 24, 24, 0) == RENDER_OK);
    assert(render_queue_submit(fault, "ok", 2, 999, 0, 24, 0) == RENDER_INVALID);
    take_until(fault, 7, RENDER_OK, &frame);
    assert(frame.width == 24 && frame.height == 24 && frame.pixels);
    uint32_t *saved = frame.pixels;
    assert(render_queue_submit(fault, "exit", 4, 8, 24, 24, 0) == RENDER_OK);
    take_until(fault, 8, RENDER_FAILED, &frame);
    assert(frame.pixels == saved && frame.id == 7 && frame.pixels[0] == 0);
    uint32_t unused_id;
    int unused_status;
    assert(!render_queue_take(fault, &unused_id, &unused_status, &frame));
    assert(frame.pixels == saved);
    assert(render_queue_submit(fault, "timeout", 7, 9, 24, 24, 0) == RENDER_OK);
    pause_ms(100);
    uint64_t start = millis();
    for (uint32_t i = 0; i < 100; ++i)
        assert(render_queue_submit(fault, "ok", 2, 9, 32 + i, 32, 0) == RENDER_OK);
    assert(millis() - start < 2000);
    take_until(fault, 9, RENDER_OK, &frame);
    assert(millis() - start < 3000);
    assert(frame.width == 131 && frame.height == 32 && frame.id == 9);
    assert(!render_queue_take(fault, &unused_id, &unused_status, &frame));
    assert(render_queue_submit(fault, "timeout", 7, 10, 24, 24, 0) == RENDER_OK);
    pause_ms(100);
    start = millis();
    render_queue_cancel(fault);
    assert(millis() - start < 2000);
    assert(render_queue_submit(fault, "ok", 2, 11, 32, 32, 0) == RENDER_OK);
    take_until(fault, 11, RENDER_OK, &frame);
    assert(frame.id == 11);
    assert(render_queue_submit(fault, "close-hang", 10, 12, 24, 24, 0) == RENDER_OK);
    pause_ms(100);
    start = millis();
    render_queue_destroy(fault);
    assert(millis() - start < 2000);
    fault = render_queue_create(argv[2], 10000, NULL, NULL);
    assert(fault && render_queue_submit(fault, "timeout", 7, 13, 24, 24, 0) == RENDER_OK);
    pause_ms(100);
    start = millis();
    render_queue_destroy(fault);
    assert(millis() - start < 2000);
    render_frame_dispose(&frame);

    wake_state wake = {.lock = PTHREAD_MUTEX_INITIALIZER};
    wake.queue = render_queue_create(argv[2], 10000, wake_take, &wake);
    assert(wake.queue);
    assert(render_queue_submit(wake.queue, "ok", 2, 20, 20, 20, 0) == RENDER_OK);
    wait_wake(&wake);
    pthread_mutex_lock(&wake.lock);
    assert(wake.id == 20 && wake.status == RENDER_OK && wake.frame.id == 20);
    pthread_mutex_unlock(&wake.lock);
    render_queue_destroy(wake.queue);
    render_frame_dispose(&wake.frame);
    pthread_mutex_destroy(&wake.lock);

    render_queue *real = render_queue_create(argv[1], 10000, NULL, NULL);
    assert(real);
    char html[] = "<style>html{background-color:#123456}</style>"
                  "<p>One two three four five six seven eight nine ten eleven twelve "
                  "thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty.</p>";
    size_t length = strlen(html);
    assert(render_queue_submit(real, html, length, 30, 800, 240, 0) == RENDER_OK);
    memset(html, 'x', length);
    take_until(real, 30, RENDER_OK, &frame);
    assert(frame.pixels && frame.pixels[0] == 0x123456);
    uint32_t wide_height = frame.document_height;
    const char narrow[] = "<style>html{background-color:#123456}</style>"
                          "<p>One two three four five six seven eight nine ten eleven twelve "
                          "thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty.</p>";
    assert(render_queue_submit(real, narrow, strlen(narrow), 31, 320, 240, 0) == RENDER_OK);
    take_until(real, 31, RENDER_OK, &frame);
    assert(frame.width == 320 && frame.pixels[0] == 0x123456 && frame.document_height > wide_height);
    render_queue_destroy(real);
    render_frame_dispose(&frame);
    assert(descriptors() == baseline);
    errno = 0;
    assert(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
    puts("renderer queue tests passed");
    return 0;
}
