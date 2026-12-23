#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#define SDL_MAIN_HANDLED
#include "window.h"
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void write_file(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    assert(file);
    size_t length = strlen(text);
    assert(fwrite(text, 1, length, file) == length && !fclose(file));
}
static void key(render_window *app, SDL_Keycode keycode, SDL_Scancode scan) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = app->window_id;
    event.key.key = keycode;
    event.key.scancode = scan;
    assert(render_window_dispatch(app, &event));
}
static void settle(render_window *app, int expected) {
    Uint64 deadline = SDL_GetTicks() + 10000;
    while (app->loading && SDL_GetTicks() < deadline) assert(render_window_step(app, 25));
    assert(!app->loading && app->status == expected);
}
static void wait_wake(render_window *app) {
    Uint64 deadline = SDL_GetTicks() + 10000;
    while (!SDL_HasEvent(app->wake_event) && SDL_GetTicks() < deadline) SDL_Delay(5);
    assert(SDL_HasEvent(app->wake_event));
}
static void finish(render_window *app, int expected) {
    wait_wake(app);
    SDL_FlushEvent(app->wake_event);
    settle(app, expected);
}
static void resize_without_receive(render_window *app, int width, int height) {
    assert(SDL_SetWindowSize(app->window, width, height) && SDL_SyncWindow(app->window));
    SDL_Event event = {0};
    event.type = SDL_EVENT_WINDOW_RESIZED;
    event.window.windowID = app->window_id;
    event.window.data1 = width;
    event.window.data2 = height;
    assert(render_window_dispatch(app, &event));
    assert(app->host.canvas.width == width && app->host.canvas.height == height);
}
static void retained(const render_window *app, const render_frame *frame,
                     const unsigned char *owned, const char *text) {
    assert(app->frame.pixels == frame->pixels && app->frame.id == frame->id &&
           app->owned == owned && app->html == owned && app->length == strlen(text) &&
           !memcmp(app->html, text, app->length));
}
int main(int argc, char **argv) {
    assert(argc == 2 && argv[1][0] == '/');
    char path[] = "/tmp/srvr-render-replace-XXXXXX";
    int fd = mkstemp(path); assert(fd >= 0); close(fd);
    write_file(path, "initial");
    unsigned char *initial = malloc(7); assert(initial); memcpy(initial, "initial", 7);
    SDL_SetMainReady();
    assert(SDL_Init(SDL_INIT_VIDEO));
    render_window app = {0};
    assert(render_window_open_file(&app, argv[1], path, initial, 7, 3000));
    finish(&app, RENDER_OK);
    render_frame saved = app.frame;
    unsigned char *owned = app.owned;
    write_file(path, "timeout");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading && app.reloading);
    SDL_Delay(100);
    key(&app, SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    assert(!app.loading && app.status == RENDER_CANCELLED);
    retained(&app, &saved, owned, "initial");
    const char *faults[] = {"stale", "nonzero"};
    for (size_t i = 0; i < sizeof faults / sizeof faults[0]; ++i) {
        write_file(path, faults[i]);
        key(&app, SDLK_R, SDL_SCANCODE_R);
        finish(&app, RENDER_FAILED);
        retained(&app, &saved, owned, "initial");
    }
    write_file(path, "timeout");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    SDL_Delay(100);
    write_file(path, "latest");
    Uint64 start = SDL_GetTicks();
    key(&app, SDLK_R, SDL_SCANCODE_R);
    finish(&app, RENDER_OK);
    assert(SDL_GetTicks() - start < 2500 && app.length == 6 && !memcmp(app.html, "latest", 6));
    saved = app.frame; owned = app.owned;

    SDL_FlushEvent(app.wake_event);
    write_file(path, "unread");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    wait_wake(&app);
    SDL_FlushEvent(app.wake_event);
    write_file(path, "reject");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    finish(&app, RENDER_REJECTED);
    retained(&app, &saved, owned, "latest");

    SDL_FlushEvent(app.wake_event);
    write_file(path, "candidate");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    wait_wake(&app);
    SDL_FlushEvent(app.wake_event);
    write_file(path, "reject");
    resize_without_receive(&app, 520, 480);
    assert(render_window_step(&app, 0));
    assert(app.loading && app.reloading && app.candidate.bytes);
    finish(&app, RENDER_OK);
    assert(app.frame.width == 520 && app.frame.height == 480 - RENDER_BAR_HEIGHT &&
           app.length == 9 && !memcmp(app.html, "candidate", 9));
    saved = app.frame; owned = app.owned;

    SDL_FlushEvent(app.wake_event);
    write_file(path, "pending");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    wait_wake(&app);
    SDL_FlushEvent(app.wake_event);
    resize_without_receive(&app, 400, 300);
    assert(render_window_step(&app, 0));
    assert(app.loading && app.reloading && app.candidate.bytes && app.candidate.length == 7 &&
           !memcmp(app.candidate.bytes, "pending", 7));
    key(&app, SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    assert(!app.loading && app.status == RENDER_CANCELLED && !app.candidate.bytes);
    retained(&app, &saved, owned, "candidate");
    render_window_close(&app);
    SDL_Quit();
    assert(!unlink(path));
    puts("renderer window replacement tests passed");
    return 0;
}
