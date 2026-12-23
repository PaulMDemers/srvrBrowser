#define _POSIX_C_SOURCE 200809L
#include "process.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static uint64_t now_ms(void) {
    struct timespec time;
    assert(!clock_gettime(CLOCK_MONOTONIC, &time));
    return (uint64_t)time.tv_sec * 1000 + (uint64_t)time.tv_nsec / 1000000;
}
static void *signal_later(void *argument) {
    int fd = *(int *)argument;
    struct timespec delay = {0, 150000000};
    while (nanosleep(&delay, &delay) && errno == EINTR) { }
    assert(write(fd, "x", 1) == 1);
    return NULL;
}
static void unchanged(const render_frame *frame, const render_frame *before, const uint32_t *copy) {
    assert(frame->id == before->id && frame->width == before->width && frame->height == before->height &&
           frame->scroll == before->scroll && frame->document_height == before->document_height &&
           frame->pixels == before->pixels &&
           !memcmp(frame->pixels, copy, (size_t)frame->width * frame->height * sizeof *copy));
}
static void no_child(void) {
    errno = 0;
    assert(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
}
static void drain(int fd) {
    char byte = 0;
    assert(read(fd, &byte, 1) == 1 && byte == 'x');
}
static void inflight(const char *fault, const char *mode, int cancel[2],
                     render_frame *frame, const render_frame *before, const uint32_t *copy) {
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, signal_later, &cancel[1]));
    uint64_t start = now_ms();
    int result = render_run_cancelable(fault, mode, strlen(mode), 9, 160, 120, 0, 10000, cancel[0], frame);
    uint64_t elapsed = now_ms() - start;
    assert(!pthread_join(thread, NULL));
    assert(result == RENDER_CANCELLED && elapsed >= 100 && elapsed < 3000);
    unchanged(frame, before, copy);
    drain(cancel[0]); /* Cancellation notification belongs to the caller. */
    no_child();
}
int main(int argc, char **argv) {
    assert(argc == 3 && argv[1][0] == '/' && argv[2][0] == '/');
    static const char html[] = "<p>Trusted renderer</p>";
    render_frame frame = {0};
    assert(render_run(argv[1], html, strlen(html), 1, 160, 120, 0, 10000, &frame) == RENDER_OK);
    render_frame before = frame;
    size_t bytes = (size_t)frame.width * frame.height * sizeof *frame.pixels;
    uint32_t *copy = malloc(bytes);
    assert(copy);
    memcpy(copy, frame.pixels, bytes);
    int cancel[2];
    assert(!pipe(cancel));

    assert(write(cancel[1], "x", 1) == 1);
    assert(render_run_cancelable(argv[1], html, strlen(html), 2, 160, 120, 0, 10000,
                                 cancel[0], &frame) == RENDER_CANCELLED);
    unchanged(&frame, &before, copy);
    drain(cancel[0]);
    no_child();
    inflight(argv[2], "timeout", cancel, &frame, &before, copy);
    inflight(argv[2], "close-hang", cancel, &frame, &before, copy);

    assert(render_run_cancelable(argv[1], html, strlen(html), 3, 160, 120, 0, 10000,
                                 cancel[0], &frame) == RENDER_OK);
    assert(frame.id == 3 && frame.pixels);
    before = frame;
    memcpy(copy, frame.pixels, bytes);
    close(cancel[1]); /* HUP also requests cancellation. */
    assert(render_run_cancelable(argv[1], html, strlen(html), 4, 160, 120, 0, 10000,
                                 cancel[0], &frame) == RENDER_CANCELLED);
    unchanged(&frame, &before, copy);
    no_child();
    close(cancel[0]);
    render_frame_dispose(&frame);
    free(copy);
    puts("renderer cancellation passed");
    return 0;
}
