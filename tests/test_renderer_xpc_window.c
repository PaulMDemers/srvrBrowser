#define _POSIX_C_SOURCE 200809L
#define SDL_MAIN_HANDLED
#include "window.h"
#include "run.h"
#include "test_ids.h"
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

extern int renderer_window_test(const char *helper, const char *fixture, const char *directory);
extern int renderer_window_reload_test(const char *helper, const char *fixture, const char *directory);

static uint64_t monotonic_ms(void) {
    struct timespec now;
    assert(!clock_gettime(CLOCK_MONOTONIC, &now));
    return (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
}

static void *signal_later(void *argument) {
    int fd = *(int *)argument;
    struct timespec delay = {0, 100000000};
    nanosleep(&delay, NULL);
    assert(write(fd, "x", 1) == 1);
    return NULL;
}
static void same(const render_frame *frame, const render_frame *saved, const uint32_t *pixels) {
    assert(frame->pixels == saved->pixels && frame->id == saved->id && frame->width == saved->width &&
           frame->height == saved->height && frame->scroll == saved->scroll &&
           frame->document_height == saved->document_height &&
           !memcmp(frame->pixels, pixels, (size_t)saved->width * saved->height * sizeof *pixels));
}
static void cancellation(const char *html, size_t length) {
    render_frame frame = {0};
    assert(render_xpc_run(html, length, 20, 64, 64, 0, 5000, &frame) == RENDER_OK && frame.pixels);
    render_frame saved = frame;
    uint32_t *pixels = malloc(64 * 64 * sizeof *pixels);
    assert(pixels);
    memcpy(pixels, frame.pixels, 64 * 64 * sizeof *pixels);
    int pipefd[2];
    assert(!pipe(pipefd) && write(pipefd[1], "x", 1) == 1);
    assert(render_xpc_run_cancelable(html, length, 21, 64, 64, 0, 5000, pipefd[0], &frame) == RENDER_CANCELLED);
    same(&frame, &saved, pixels);
    char byte = 0;
    assert(read(pipefd[0], &byte, 1) == 1 && byte == 'x');
    close(pipefd[0]); close(pipefd[1]);
    assert(!pipe(pipefd));
    close(pipefd[1]);
    assert(render_xpc_run_cancelable(html, length, 22, 64, 64, 0, 5000, pipefd[0], &frame) == RENDER_CANCELLED);
    same(&frame, &saved, pixels);
    close(pipefd[0]);
    assert(!pipe(pipefd));
    assert(render_xpc_run_cancelable(html, length, 24, 64, 64, 0, 5000, pipefd[1], &frame) == RENDER_INVALID);
    same(&frame, &saved, pixels);
    assert(render_xpc_run_cancelable(html, length, 25, 64, 64, 0, 5000, -2, &frame) == RENDER_INVALID);
    same(&frame, &saved, pixels);
    pthread_t worker;
    assert(!pthread_create(&worker, NULL, signal_later, &pipefd[1]));
    uint64_t started = monotonic_ms();
    assert(render_xpc_run_cancelable(html, length, RENDER_TEST_STALL, 64, 64, 0, 5000, pipefd[0], &frame) == RENDER_CANCELLED);
    assert(monotonic_ms() - started < 900);
    assert(!pthread_join(worker, NULL));
    byte = 0;
    assert(read(pipefd[0], &byte, 1) == 1 && byte == 'x');
    same(&frame, &saved, pixels);
    close(pipefd[0]); close(pipefd[1]);
    assert(render_xpc_run(html, length, 23, 64, 64, 0, 5000, &frame) == RENDER_OK && frame.id == 23);
    render_frame_dispose(&frame);
    free(pixels);
}
static void key(render_window *app, SDL_Keycode code, SDL_Scancode scan) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = app->window_id;
    event.key.key = code;
    event.key.scancode = scan;
    assert(render_window_dispatch(app, &event));
}
static void settle(render_window *app, int expected) {
    Uint64 deadline = SDL_GetTicks() + 10000;
    while (app->loading && SDL_GetTicks() < deadline) assert(render_window_step(app, 25));
    assert(!app->loading && app->status == expected);
}
static void displayed(render_window *app, const render_frame *saved, const uint32_t *pixels) {
    assert(render_window_step(app, 0));
    same(&app->frame, saved, pixels);
    const struct desk_canvas *canvas = &app->host.canvas;
    assert(desk_canvas_scale(canvas) == 1 && canvas->width >= (int)saved->width &&
           canvas->height - RENDER_BAR_HEIGHT >= (int)saved->height);
    for (uint32_t y = 0; y < saved->height; ++y)
        assert(!memcmp(canvas->pixels + (RENDER_BAR_HEIGHT + y) * canvas->stride,
                       pixels + (size_t)y * saved->width, saved->width * sizeof *pixels));
}
static void recovery(void) {
    const char html[] = "<p>Static renderer window</p>";
    cancellation(html, strlen(html));
    SDL_SetMainReady();
    assert(SDL_Init(SDL_INIT_VIDEO));
    assert(!render_queue_create("/bin/true", 3000, NULL, NULL));
    render_window invalid = {0};
    assert(!render_window_open(&invalid, "/bin/true", html, strlen(html), 3000));
    render_window_close(&invalid);
    render_window app = {0};
    assert(render_window_open(&app, NULL, html, strlen(html), 3000));
    settle(&app, RENDER_OK);
    render_frame saved = app.frame;
    size_t bytes = (size_t)saved.width * saved.height * sizeof *saved.pixels;
    uint32_t *pixels = malloc(bytes); assert(pixels);
    memcpy(pixels, saved.pixels, bytes);
    app.id = RENDER_TEST_STALL - 1;
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading && app.id == RENDER_TEST_STALL);
    SDL_Delay(100);
    key(&app, SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    assert(!app.loading && app.status == RENDER_CANCELLED);
    displayed(&app, &saved, pixels);
    assert(app.html == html && app.length == strlen(html));
    app.id = RENDER_TEST_STALL - 1;
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading);
    SDL_Delay(100);
    app.id = 100;
    key(&app, SDLK_R, SDL_SCANCODE_R);
    settle(&app, RENDER_OK);
    assert(app.frame.id == 101 && app.html == html && app.length == strlen(html));
    free(pixels);
    saved = app.frame;
    bytes = (size_t)saved.width * saved.height * sizeof *saved.pixels;
    pixels = malloc(bytes); assert(pixels);
    memcpy(pixels, saved.pixels, bytes);
    app.id = RENDER_TEST_DISCONNECT - 1;
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading && app.id == RENDER_TEST_DISCONNECT);
    settle(&app, RENDER_FAILED);
    displayed(&app, &saved, pixels);
    assert(app.html == html && app.length == strlen(html));
    app.id = 200;
    key(&app, SDLK_R, SDL_SCANCODE_R);
    settle(&app, RENDER_OK);
    assert(app.frame.id == 201);
    render_usage usage = render_queue_usage(app.queue);
    assert(!usage.spawned && !usage.reaped);
    app.id = RENDER_TEST_STALL - 1;
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading);
    SDL_Delay(100);
    Uint64 start = SDL_GetTicks();
    render_window_close(&app);
    assert(SDL_GetTicks() - start < 900);
    free(pixels);
    SDL_Quit();
}
int main(int argc, char **argv) {
    assert(argc >= 2);
    if (!strcmp(argv[1], "recovery")) {
        assert(argc == 2);
        recovery();
    } else {
        assert((argc == 3 || argc == 4) && (!strcmp(argv[1], "present") || !strcmp(argv[1], "reload")));
        const char *directory = argc == 4 ? argv[3] : NULL;
        return !strcmp(argv[1], "present") ? renderer_window_test(NULL, argv[2], directory)
                                             : renderer_window_reload_test(NULL, argv[2], directory);
    }
    puts("XPC renderer window recovery passed");
    return 0;
}
