#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "queue.h"
#include "wire.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { WIDTH = 80, HEIGHT = 48, ROUNDS = 20 };

typedef struct {
    const char *target, *temporary;
    const unsigned char *pages[2];
    size_t lengths[2];
    pthread_mutex_t lock;
    pthread_cond_t changed;
    unsigned requested, completed;
    bool stop;
} writer_state;

static void write_all(int fd, const unsigned char *bytes, size_t length) {
    while (length) {
        ssize_t n = write(fd, bytes, length);
        if (n < 0 && errno == EINTR) continue;
        assert(n > 0);
        bytes += (size_t)n;
        length -= (size_t)n;
    }
}

static void *writer(void *context) {
    writer_state *state = context;
    pthread_mutex_lock(&state->lock);
    while (!state->stop) {
        while (!state->stop && state->requested == state->completed)
            pthread_cond_wait(&state->changed, &state->lock);
        if (state->stop) break;
        unsigned page = state->completed % 2;
        pthread_mutex_unlock(&state->lock);
        int fd = open(state->temporary, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        assert(fd >= 0);
        write_all(fd, state->pages[page], state->lengths[page]);
        assert(!close(fd) && !rename(state->temporary, state->target));
        pthread_mutex_lock(&state->lock);
        ++state->completed;
        pthread_cond_signal(&state->changed);
    }
    pthread_mutex_unlock(&state->lock);
    return NULL;
}

static void replace_once(writer_state *state) {
    struct timespec deadline;
    assert(!clock_gettime(CLOCK_REALTIME, &deadline));
    deadline.tv_sec += 15;
    pthread_mutex_lock(&state->lock);
    unsigned next = ++state->requested;
    pthread_cond_signal(&state->changed);
    while (state->completed < next)
        assert(!pthread_cond_timedwait(&state->changed, &state->lock, &deadline));
    pthread_mutex_unlock(&state->lock);
}

static uint64_t millis(void) {
    struct timespec now;
    assert(!clock_gettime(CLOCK_MONOTONIC, &now));
    return (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
}

static void wait_result(render_queue *queue, uint32_t expected, render_frame *frame,
                        render_source *source) {
    uint64_t deadline = millis() + 15000;
    while (millis() < deadline) {
        uint32_t id;
        int status;
        if (render_queue_take_source(queue, &id, &status, frame, source)) {
            if (id != expected || status != RENDER_OK) {
                render_usage u = render_queue_usage(queue);
                fprintf(stderr, "reload expected %u got %u status %d after %" PRIu64
                        " ms, spawned=%" PRIu64 " reaped=%" PRIu64 " cpu_us=%" PRIu64 "\n",
                        expected, id, status, millis() - (deadline - 15000),
                        u.spawned, u.reaped, u.user_us + u.system_us);
            }
            assert(id == expected && status == RENDER_OK);
            return;
        }
        struct timespec pause = {0, 3000000};
        while (nanosleep(&pause, &pause) && errno == EINTR) { }
    }
    assert(!"file renderer timed out");
}

static void check_frame(const writer_state *state, uint32_t id, const render_frame *frame,
                        const render_source *source) {
    int page = -1;
    for (int i = 0; i < 2; ++i)
        if (source->length == state->lengths[i] &&
            !memcmp(source->bytes, state->pages[i], source->length)) page = i;
    assert(page >= 0 && frame->id == id && frame->width == WIDTH && frame->height == HEIGHT &&
           frame->scroll == 0 && frame->pixels);
    uint32_t color = page ? 0x245b47 : 0x17324d;
    for (size_t i = 0; i < (size_t)WIDTH * HEIGHT; ++i) assert(frame->pixels[i] == color);
}

int main(int argc, char **argv) {
    assert(argc == 2 && argv[1][0] == '/');
    char directory[] = "/tmp/srvr-reload-stress-XXXXXX";
    assert(mkdtemp(directory));
    char target[256], temporary[256];
    assert(snprintf(target, sizeof target, "%s/page.html", directory) > 0);
    assert(snprintf(temporary, sizeof temporary, "%s/next.html", directory) > 0);
    static const unsigned char small[] = "<style>html{background-color:#17324d}</style><!--A-->";
    static const char prefix[] = "<style>html{background-color:#245b47}</style><!--";
    static const char suffix[] = "-->";
    size_t big_length = WIRE_MAX_INPUT - 128;
    unsigned char *big = malloc(big_length);
    assert(big && big_length > sizeof prefix + sizeof suffix);
    memcpy(big, prefix, sizeof prefix - 1);
    memset(big + sizeof prefix - 1, 'B', big_length - (sizeof prefix - 1) - (sizeof suffix - 1));
    memcpy(big + big_length - (sizeof suffix - 1), suffix, sizeof suffix - 1);
    writer_state state = {.target = target, .temporary = temporary,
                          .pages = {small, big}, .lengths = {sizeof small - 1, big_length},
                          .lock = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER};
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, writer, &state));
    replace_once(&state);
    render_queue *queue = render_queue_create(argv[1], 10000, NULL, NULL);
    assert(queue);
    render_frame frame = {0};
    for (uint32_t i = 1; i <= ROUNDS; ++i) {
        assert(render_queue_submit_file(queue, target, i, WIDTH, HEIGHT) == RENDER_OK);
        replace_once(&state);
        render_source source = {0};
        wait_result(queue, i, &frame, &source);
        check_frame(&state, i, &frame, &source);
        free(source.bytes);
    }
    assert(render_queue_submit_file(queue, target, 100, WIDTH, HEIGHT) == RENDER_OK);
    render_queue_cancel(queue);
    replace_once(&state);
    assert(render_queue_submit_file(queue, target, 101, WIDTH, HEIGHT) == RENDER_OK);
    render_source source = {0};
    wait_result(queue, 101, &frame, &source);
    assert(source.length == big_length);
    check_frame(&state, 101, &frame, &source);
    free(source.bytes);
    uint32_t ignored_id;
    int ignored_status;
    assert(!render_queue_take(queue, &ignored_id, &ignored_status, &frame));
    render_usage usage = render_queue_destroy(queue);
    assert(usage.spawned == usage.reaped && usage.spawned >= ROUNDS + 1 &&
           usage.spawned <= ROUNDS + 2 && usage.peak_bytes > 0);
    render_frame_dispose(&frame);
    pthread_mutex_lock(&state.lock);
    state.stop = true;
    pthread_cond_signal(&state.changed);
    pthread_mutex_unlock(&state.lock);
    assert(!pthread_join(thread, NULL));
    assert(!pthread_cond_destroy(&state.changed) && !pthread_mutex_destroy(&state.lock));
    assert(!unlink(target) && !rmdir(directory));
    free(big);
    errno = 0;
    assert(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
    printf("renderer file reload stress passed: spawned=%" PRIu64 " reaped=%" PRIu64
           " cpu_us=%" PRIu64 " peak_bytes=%" PRIu64 "\n",
           usage.spawned, usage.reaped, usage.user_us + usage.system_us, usage.peak_bytes);
    return 0;
}
