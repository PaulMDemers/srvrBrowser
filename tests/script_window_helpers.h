#ifndef SB_SCRIPT_WINDOW_HELPERS_H
#define SB_SCRIPT_WINDOW_HELPERS_H
#include "preview.h"
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static inline void dispatch(script_preview *preview, SDL_Event *event, uint64_t time) {
    assert(!preview_dispatch(preview, event, time));
}
static inline void startup_geometry(script_preview *preview) {
    viewer *app = &preview->app;
    int width, height;
    assert(SDL_GetWindowSize(app->window, &width, &height));
    assert(width == 800 && height == 600);
    assert(app->host.coordinate_scale > 0);
    int logical_width = (int)(width / (double)app->host.coordinate_scale);
    int logical_height = (int)(height / (double)app->host.coordinate_scale);
    struct desk_canvas *canvas = &app->host.canvas;
    assert(canvas->width == logical_width && canvas->height == logical_height);
    assert(desk_canvas_scale(canvas) == 2 && canvas->stride == logical_width * 2);
    assert(desk_canvas_pixel_width(canvas) == logical_width * 2 &&
           desk_canvas_pixel_height(canvas) == logical_height * 2);
    assert(app->page.frame.x == 0 && app->page.frame.y == 0 &&
           app->page.frame.w == logical_width && app->page.frame.h == logical_height);
}
static inline void focus(script_preview *preview, uint64_t time) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    event.window.windowID = SDL_GetWindowID(preview->app.window);
    dispatch(preview, &event, time);
}
static inline void key(script_preview *preview, SDL_Scancode code, SDL_Keymod mod, uint64_t time) {
    SDL_Event event = {0};
    event.key.windowID = SDL_GetWindowID(preview->app.window);
    event.key.scancode = code;
    event.key.mod = mod;
    event.type = SDL_EVENT_KEY_DOWN;
    dispatch(preview, &event, time);
    event.type = SDL_EVENT_KEY_UP;
    dispatch(preview, &event, time);
}
static inline void click(script_preview *preview, size_t target, uint64_t time) {
    int x, y, w, h;
    viewer *app = &preview->app;
    assert(!sb_view_control_box(app->view, target, &x, &y, &w, &h));
    SDL_Event event = {0};
    event.button.windowID = SDL_GetWindowID(app->window);
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = (app->page.frame.x + x + w / 2) * app->host.coordinate_scale;
    event.button.y = (app->page.frame.y + y - app->viewport.vertical.offset + h / 2) *
                     app->host.coordinate_scale;
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    dispatch(preview, &event, time);
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    dispatch(preview, &event, time);
}
static inline void resize(script_preview *preview, int width, int height, uint64_t time) {
    assert(SDL_SetWindowSize(preview->app.window, width, height));
    assert(SDL_SyncWindow(preview->app.window));
    SDL_Event event;
    while (SDL_PollEvent(&event))
        dispatch(preview, &event, time);
    event = (SDL_Event){0};
    event.type = SDL_EVENT_WINDOW_RESIZED;
    event.window.windowID = SDL_GetWindowID(preview->app.window);
    event.window.data1 = width;
    event.window.data2 = height;
    dispatch(preview, &event, time);
}
static inline uint64_t frame(script_preview *preview, const char *directory, const char *name) {
    assert(!viewer_present(&preview->app));
    SDL_Surface *surface = SDL_GetWindowSurface(preview->app.window);
    assert(surface);
    FILE *out = NULL;
    if (directory) {
        char path[1024];
        int n = snprintf(path, sizeof path, "%s/%s.ppm", directory, name);
        assert(n > 0 && (size_t)n < sizeof path);
        out = fopen(path, "wb");
        assert(out && fprintf(out, "P6\n%d %d\n255\n", surface->w, surface->h) > 0);
    }
    uint64_t hash = UINT64_C(1469598103934665603);
    for (int y = 0; y < surface->h; ++y) {
        for (int x = 0; x < surface->w; ++x) {
            Uint8 r, g, b, a;
            assert(SDL_ReadSurfacePixel(surface, x, y, &r, &g, &b, &a));
            unsigned char bytes[] = {r, g, b};
            for (size_t i = 0; i < sizeof bytes; ++i)
                hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
            if (out)
                assert(fwrite(bytes, 1, sizeof bytes, out) == sizeof bytes);
        }
    }
    if (out)
        assert(!fclose(out));
    return hash;
}
static inline void tick(script_preview *preview, uint64_t now, int expected_wait) {
    int wait = -2;
    assert(!preview_tick(preview, now, &wait) && wait == expected_wait);
}
#endif
