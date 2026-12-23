#define SDL_MAIN_HANDLED
#include "window.h"
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void settle(render_window *app, int expected) {
    Uint64 deadline = SDL_GetTicks() + 10000;
    while (app->loading && SDL_GetTicks() < deadline) assert(render_window_step(app, 25));
    assert(!app->loading && app->status == expected);
    assert(render_window_step(app, 0));
}
static void key(render_window *app, SDL_Keycode code, SDL_Scancode scan) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = SDL_GetWindowID(app->window);
    event.key.key = code;
    event.key.scancode = scan;
    assert(render_window_dispatch(app, &event));
}
static void mouse_button(render_window *app, Uint32 type) {
    SDL_Event event = {0};
    event.button.windowID = SDL_GetWindowID(app->window);
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = 748;
    event.button.y = 22;
    event.type = type;
    assert(render_window_dispatch(app, &event));
}
static void click_button(render_window *app) {
    mouse_button(app, SDL_EVENT_MOUSE_BUTTON_DOWN);
    mouse_button(app, SDL_EVENT_MOUSE_BUTTON_UP);
}
static void use(render_window *app, const char *mode) {
    app->html = mode;
    app->length = strlen(mode);
}
static void capture(render_window *app, const char *directory, const char *name) {
    if (!directory) return;
    assert(render_window_step(app, 0));
    char path[1024];
    int n = snprintf(path, sizeof path, "%s/%s.bmp", directory, name);
    assert(n > 0 && (size_t)n < sizeof path);
    assert(SDL_SaveBMP(SDL_GetWindowSurface(app->window), path));
}
static void same_frame(const render_window *app, const render_frame *saved, const uint32_t *pixels) {
    assert(app->frame.pixels == saved->pixels && app->frame.id == saved->id &&
           app->frame.width == saved->width && app->frame.height == saved->height &&
           app->frame.scroll == saved->scroll && app->frame.document_height == saved->document_height);
    assert(!memcmp(app->frame.pixels, pixels,
                   (size_t)saved->width * saved->height * sizeof *pixels));
    const struct desk_canvas *canvas = &app->host.canvas;
    assert(desk_canvas_scale(canvas) == 1 && canvas->width >= (int)saved->width &&
           canvas->height - RENDER_BAR_HEIGHT >= (int)saved->height);
    for (uint32_t y = 0; y < saved->height; ++y)
        assert(!memcmp(canvas->pixels + (RENDER_BAR_HEIGHT + y) * canvas->stride,
                       pixels + (size_t)y * saved->width, saved->width * sizeof *pixels));
}
int main(int argc, char **argv) {
    assert((argc == 2 || argc == 3) && argv[1][0] == '/');
    const char *directory = argc == 3 ? argv[2] : NULL;
    SDL_SetMainReady();
    assert(SDL_Init(SDL_INIT_VIDEO));
    render_window app = {0};
    assert(render_window_open(&app, argv[1], "exit", 4, 1500));
    settle(&app, RENDER_FAILED);
    assert(!app.frame.pixels);
    capture(&app, directory, "renderer-unavailable");
    use(&app, "ok");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading);
    settle(&app, RENDER_OK);
    assert(app.frame.pixels && app.frame.width == 800 && app.frame.height == 600 - RENDER_BAR_HEIGHT);
    capture(&app, directory, "renderer-good");
    render_frame saved = app.frame;
    size_t count = (size_t)saved.width * saved.height;
    uint32_t *pixels = malloc(count * sizeof *pixels);
    assert(pixels);
    memcpy(pixels, saved.pixels, count * sizeof *pixels);
    const struct { const char *name; int status; } faults[] = {
        {"timeout", RENDER_TIMEOUT}, {"reject", RENDER_REJECTED},
        {"exit", RENDER_FAILED}, {"stale", RENDER_FAILED}
    };
    for (size_t i = 0; i < sizeof faults / sizeof faults[0]; ++i) {
        use(&app, faults[i].name);
        key(&app, SDLK_R, SDL_SCANCODE_R);
        assert(app.loading);
        settle(&app, faults[i].status);
        same_frame(&app, &saved, pixels);
    }
    capture(&app, directory, "renderer-error");
    use(&app, "timeout");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading);
    click_button(&app);
    assert(!app.loading && app.status == RENDER_CANCELLED);
    assert(render_window_step(&app, 0));
    same_frame(&app, &saved, pixels);
    use(&app, "timeout");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading);
    key(&app, SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    assert(!app.loading && app.status == RENDER_CANCELLED);
    assert(render_window_step(&app, 0));
    same_frame(&app, &saved, pixels);
    use(&app, "ok");
    click_button(&app);
    assert(app.loading);
    settle(&app, RENDER_OK);
    assert(app.frame.pixels && app.frame.id != saved.id);
    free(pixels);
    saved = app.frame;
    use(&app, "ok");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading);
    mouse_button(&app, SDL_EVENT_MOUSE_BUTTON_DOWN);
    settle(&app, RENDER_OK);
    uint32_t finished_id = app.frame.id;
    mouse_button(&app, SDL_EVENT_MOUSE_BUTTON_UP);
    assert(render_window_step(&app, 0));
    assert(!app.loading && app.status == RENDER_OK && app.frame.id == finished_id);
    use(&app, "timeout");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading);
    use(&app, "ok");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading);
    settle(&app, RENDER_OK);
    assert(app.frame.id != saved.id);
    capture(&app, directory, "renderer-recovered");
    use(&app, "close-hang");
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading);
    SDL_Delay(100);
    Uint64 start = SDL_GetTicks();
    SDL_Event close_event = {0};
    close_event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    close_event.window.windowID = SDL_GetWindowID(app.window);
    assert(!render_window_dispatch(&app, &close_event));
    render_window_close(&app);
    assert(SDL_GetTicks() - start < 1000);
    SDL_Quit();
    puts("renderer window error tests passed");
    return 0;
}
