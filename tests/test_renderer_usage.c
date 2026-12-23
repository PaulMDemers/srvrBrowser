#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "process.h"
#include "queue.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static uint64_t millis(void) {
    struct timespec now;
    assert(!clock_gettime(CLOCK_MONOTONIC, &now));
    return (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
}
static void pause_ms(long ms) {
    struct timespec delay = {ms / 1000, (ms % 1000) * 1000000};
    nanosleep(&delay, NULL);
}
static char *read_file(const char *path, size_t *length) {
    FILE *file = fopen(path, "rb"); assert(file && !fseek(file, 0, SEEK_END));
    long n = ftell(file); assert(n > 0 && !fseek(file, 0, SEEK_SET));
    char *data = malloc((size_t)n); assert(data);
    assert(fread(data, 1, (size_t)n, file) == (size_t)n && !fclose(file));
    *length = (size_t)n;
    return data;
}
static void wait_job(render_queue *queue, uint32_t expected, int expected_status, render_frame *frame) {
    uint64_t deadline = millis() + 10000;
    do {
        uint32_t id;
        int status;
        if (render_queue_take(queue, &id, &status, frame)) {
            assert(id == expected && status == expected_status);
            return;
        }
        pause_ms(5);
    } while (millis() < deadline);
    assert(!"Timed out waiting for measured queue job");
}
static void counts(render_usage stats, uint64_t expected) {
    assert(stats.spawned == expected && stats.reaped == expected);
}
int main(int argc, char **argv) {
    assert(argc == 4 && argv[1][0] == '/' && argv[2][0] == '/' && argv[3][0] == '/');
    size_t length;
    char *html = read_file(argv[3], &length);
    render_frame frame = {0};
    render_usage usage = {99, 99, 99, 99, 99};
    assert(render_run_measured(argv[1], html, length, 0, 320, 240, 0, 1000, -1, &frame, &usage) == RENDER_INVALID);
    assert(!usage.spawned && !usage.reaped && !usage.user_us && !usage.system_us && !usage.peak_bytes);
    int cancel_pipe[2]; assert(!pipe(cancel_pipe));
    assert(write(cancel_pipe[1], "x", 1) == 1);
    assert(render_run_measured(argv[1], html, length, 1, 320, 240, 0, 1000, cancel_pipe[0], &frame, &usage) == RENDER_CANCELLED);
    assert(!usage.spawned && !usage.reaped && !usage.user_us && !usage.system_us && !usage.peak_bytes);
    close(cancel_pipe[0]); close(cancel_pipe[1]);
    assert(render_run_measured(argv[1], html, length, 2, 320, 240, 0, 10000, -1, &frame, &usage) == RENDER_OK);
    counts(usage, 1);
    assert(usage.peak_bytes > 0 && frame.pixels);
    printf("real renderer user=%llu us system=%llu us peak=%llu bytes\n",
           (unsigned long long)usage.user_us, (unsigned long long)usage.system_us,
           (unsigned long long)usage.peak_bytes);
    assert(render_run_measured(argv[2], "reject", 6, 3, 32, 32, 0, 5000, -1, &frame, &usage) == RENDER_REJECTED);
    counts(usage, 1);
    assert(render_run_measured(argv[2], "exit", 4, 4, 32, 32, 0, 5000, -1, &frame, &usage) == RENDER_FAILED);
    counts(usage, 1);
    assert(render_run_measured(argv[2], "timeout", 7, 5, 32, 32, 0, 500, -1, &frame, &usage) == RENDER_TIMEOUT);
    counts(usage, 1);
    assert(render_run_measured(argv[1], html, length, 6, 320, 240, 0, 10000, -1, &frame, NULL) == RENDER_OK);
    render_frame_dispose(&frame);

    render_queue *queue = render_queue_create(argv[2], 500, NULL, NULL);
    assert(queue);
    counts(render_queue_usage(queue), 0);
    assert(render_queue_submit(queue, "ok", 2, 10, 32, 32, 0) == RENDER_OK);
    wait_job(queue, 10, RENDER_OK, &frame);
    render_usage first = render_queue_usage(queue); counts(first, 1);
    assert(render_queue_submit(queue, "reject", 6, 11, 32, 32, 0) == RENDER_OK);
    wait_job(queue, 11, RENDER_REJECTED, &frame);
    render_usage second = render_queue_usage(queue); counts(second, 2);
    assert(second.user_us >= first.user_us && second.system_us >= first.system_us && second.peak_bytes >= first.peak_bytes);
    assert(render_queue_submit(queue, "timeout", 7, 12, 32, 32, 0) == RENDER_OK);
    wait_job(queue, 12, RENDER_TIMEOUT, &frame);
    counts(render_queue_usage(queue), 3);
    char missing[] = "/tmp/srvr-usage-missing-XXXXXX";
    int fd = mkstemp(missing); assert(fd >= 0); close(fd); assert(!unlink(missing));
    assert(render_queue_submit_file(queue, missing, 13, 32, 32) == RENDER_OK);
    wait_job(queue, 13, RENDER_FILE_ERROR, &frame);
    counts(render_queue_usage(queue), 3);
    assert(render_queue_submit(queue, "timeout", 7, 14, 32, 32, 0) == RENDER_OK);
    pause_ms(100);
    render_queue_cancel(queue);
    assert(render_queue_submit(queue, "ok", 2, 15, 32, 32, 0) == RENDER_OK);
    wait_job(queue, 15, RENDER_OK, &frame);
    render_usage after = render_queue_usage(queue);
    assert(after.spawned == after.reaped && after.spawned >= 4 && after.spawned <= 5);
    assert(after.user_us >= second.user_us && after.system_us >= second.system_us && after.peak_bytes >= second.peak_bytes);
    assert(render_queue_submit(queue, "timeout", 7, 16, 32, 32, 0) == RENDER_OK);
    pause_ms(100);
    render_usage final = render_queue_destroy(queue);
    assert(final.spawned == final.reaped && final.spawned >= after.spawned &&
           final.user_us >= after.user_us && final.system_us >= after.system_us &&
           final.peak_bytes >= after.peak_bytes);
    render_frame_dispose(&frame);
    free(html);
    puts("renderer usage tests passed");
    return 0;
}
