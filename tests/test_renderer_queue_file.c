#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "queue.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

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
static void path(char *out, size_t size, const char *dir, const char *name) {
    int n = snprintf(out, size, "%s/%s", dir, name);
    assert(n > 0 && (size_t)n < size);
}
static void write_file(const char *filename, const char *data) {
    FILE *file = fopen(filename, "wb"); assert(file);
    size_t length = strlen(data);
    assert(fwrite(data, 1, length, file) == length && !fclose(file));
}
static void take(render_queue *queue, uint32_t expected, int outcome,
                 render_frame *frame, render_source *source) {
    uint64_t end = millis() + 10000;
    do {
        uint32_t id;
        int status;
        if (render_queue_take_source(queue, &id, &status, frame, source)) {
            if (id != expected || status != outcome)
                fprintf(stderr, "File job %u expected status %d, got job %u status %d\n",
                        (unsigned)expected, outcome, (unsigned)id, status);
            assert(id == expected && status == outcome);
            return;
        }
        pause_ms(5);
    } while (millis() < end);
    assert(!"renderer file job timed out");
}
static void wake(void *context) { atomic_fetch_add((atomic_int *)context, 1); }

int main(int argc, char **argv) {
    assert(argc == 4 && argv[1][0] == '/' && argv[2][0] == '/' && argv[3][0] == '/');
    int baseline = descriptors();
    char temp[] = "/tmp/srvr-render-queue-XXXXXX";
    char *dir = mkdtemp(temp); assert(dir);
    char good[1024], reject[1024], bad[1024], slow[1024], missing[1024];
    path(good, sizeof good, dir, "good file");
    path(reject, sizeof reject, dir, "not-a-reject-path");
    path(bad, sizeof bad, dir, "exit");
    path(slow, sizeof slow, dir, "slow");
    path(missing, sizeof missing, dir, "missing");
    write_file(good, "ok"); write_file(reject, "reject");
    write_file(bad, "exit"); write_file(slow, "timeout");
    render_queue *queue = render_queue_create(argv[1], 10000, NULL, NULL);
    assert(queue);
    render_frame frame = {0};
    render_source source = {0};
    char copied_path[1024];
    strcpy(copied_path, good);
    assert(render_queue_submit_file(queue, copied_path, 1, 32, 32) == RENDER_OK);
    memset(copied_path, 'x', strlen(copied_path));
    assert(render_queue_submit_file(queue, "relative", 2, 32, 32) == RENDER_INVALID);
    assert(render_queue_submit_file(queue, NULL, 2, 32, 32) == RENDER_INVALID);
    assert(render_queue_submit_file(queue, good, 0, 32, 32) == RENDER_INVALID);
    assert(render_queue_submit_file(queue, good, 2, 0, 32) == RENDER_INVALID);
    take(queue, 1, RENDER_OK, &frame, &source);
    assert(frame.id == 1 && frame.scroll == 0 && source.length == 2 && !memcmp(source.bytes, "ok", 2));
    free(source.bytes); source = (render_source){0};
    uint32_t *prior = frame.pixels;
    assert(render_queue_submit_file(queue, reject, 3, 32, 32) == RENDER_OK);
    take(queue, 3, RENDER_REJECTED, &frame, &source);
    assert(frame.pixels == prior && frame.id == 1 && !source.bytes && !source.length);
    assert(render_queue_submit_file(queue, bad, 4, 32, 32) == RENDER_OK);
    take(queue, 4, RENDER_FAILED, &frame, &source);
    assert(frame.pixels == prior && frame.id == 1 && !source.bytes && !source.length);
    assert(render_queue_submit_file(queue, missing, 5, 32, 32) == RENDER_OK);
    take(queue, 5, RENDER_FILE_ERROR, &frame, &source);
    assert(frame.pixels == prior && frame.id == 1 && !source.bytes && !source.length);
    assert(render_queue_submit_file(queue, slow, 6, 32, 32) == RENDER_OK);
    pause_ms(100);
    uint64_t started = millis();
    assert(render_queue_submit(queue, "ok", 2, 6, 48, 32, 0) == RENDER_OK);
    take(queue, 6, RENDER_OK, &frame, &source);
    assert(millis() - started < 3000 && frame.width == 48 && !source.bytes && !source.length);
    assert(render_queue_submit(queue, "timeout", 7, 7, 32, 32, 0) == RENDER_OK);
    pause_ms(100);
    started = millis();
    assert(render_queue_submit_file(queue, good, 7, 49, 32) == RENDER_OK);
    take(queue, 7, RENDER_OK, &frame, &source);
    assert(millis() - started < 3000 && frame.width == 49 && source.length == 2 && !memcmp(source.bytes, "ok", 2));
    free(source.bytes); source = (render_source){0};
    assert(render_queue_submit_file(queue, slow, 8, 32, 32) == RENDER_OK);
    pause_ms(100);
    render_queue_cancel(queue);
    assert(render_queue_submit_file(queue, good, 9, 32, 32) == RENDER_OK);
    take(queue, 9, RENDER_OK, &frame, &source);
    assert(source.length == 2 && !memcmp(source.bytes, "ok", 2));
    free(source.bytes); source = (render_source){0};
    assert(render_queue_submit_file(queue, good, 10, 32, 32) == RENDER_OK);
    uint64_t until = millis() + 10000;
    uint32_t id = 0; int status = -1;
    while (!render_queue_take(queue, &id, &status, &frame) && millis() < until) pause_ms(5);
    assert(id == 10 && status == RENDER_OK);
    render_queue_destroy(queue);
    atomic_int notified = 0;
    queue = render_queue_create(argv[1], 10000, wake, &notified);
    assert(queue && render_queue_submit_file(queue, good, 11, 32, 32) == RENDER_OK);
    until = millis() + 10000;
    while (!atomic_load(&notified) && millis() < until) pause_ms(5);
    assert(atomic_load(&notified)); /* Supersede a completed but unread source. */
    assert(render_queue_submit_file(queue, slow, 12, 32, 32) == RENDER_OK);
    pause_ms(100);
    started = millis();
    render_queue_destroy(queue);
    assert(millis() - started < 2000);
    render_frame_dispose(&frame);

    queue = render_queue_create(argv[2], 10000, NULL, NULL);
    assert(queue && render_queue_submit_file(queue, argv[3], 20, 320, 240) == RENDER_OK);
    take(queue, 20, RENDER_OK, &frame, &source);
    FILE *fixture = fopen(argv[3], "rb"); assert(fixture);
    assert(!fseek(fixture, 0, SEEK_END)); long size = ftell(fixture);
    assert(size > 0 && !fseek(fixture, 0, SEEK_SET) && source.length == (size_t)size);
    unsigned char *original = malloc(source.length); assert(original);
    assert(fread(original, 1, source.length, fixture) == source.length && !fclose(fixture));
    assert(!memcmp(original, source.bytes, source.length) && frame.width == 320 && frame.height == 240);
    free(original);
    render_queue_destroy(queue);
    assert(source.length == (size_t)size && !memcmp(source.bytes, "<!doctype", 9));
    free(source.bytes);
    render_frame_dispose(&frame);
    assert(!unlink(good) && !unlink(reject) && !unlink(bad) && !unlink(slow) && !rmdir(dir));
    assert(descriptors() == baseline);
    errno = 0;
    assert(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
    puts("renderer file queue tests passed");
    return 0;
}
