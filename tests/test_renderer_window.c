#define SDL_MAIN_HANDLED
#include "window.h"
#include "input.h"
#include <srvr_browser/srvrui.h>
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void await_frame(render_window *app) {
    uint64_t deadline = SDL_GetTicks() + 10000;
    do {
        assert(render_window_step(app, 25));
        if (!app->loading && app->frame.pixels && app->frame.id == app->id) {
            assert(app->status == RENDER_OK && !app->failed);
            return;
        }
    } while (SDL_GetTicks() < deadline);
    assert(!"renderer window timed out");
}
static void compare(render_window *app, const unsigned char *html, size_t length) {
    const render_frame *frame = &app->frame;
    assert(frame->pixels && frame->id == app->id && frame->scroll == app->scroll);
    assert(frame->width == (uint32_t)app->host.canvas.width &&
           frame->height == (uint32_t)(app->host.canvas.height - RENDER_BAR_HEIGHT));
    size_t count = (size_t)frame->width * frame->height;
    uint32_t *expected = calloc(count, sizeof *expected);
    assert(expected);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, (int)frame->width));
    assert(frame->document_height == (uint32_t)sb_view_height(view));
    struct desk_canvas canvas;
    assert(!desk_canvas_init(&canvas, expected, (int)frame->width, (int)frame->height, (int)frame->width));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, (int)frame->width, (int)frame->height},
                            (int)frame->scroll));
    assert(!memcmp(frame->pixels, expected, count * sizeof *expected));

    SDL_Surface *surface = SDL_GetWindowSurface(app->window);
    assert(surface && surface->w >= app->host.canvas.width && surface->h >= app->host.canvas.height);
    for (uint32_t y = 0; y < frame->height; ++y) {
        for (uint32_t x = 0; x < frame->width; ++x) {
            uint32_t pixel = expected[(size_t)y * frame->width + x];
            assert((app->host.canvas.pixels[(size_t)(y + RENDER_BAR_HEIGHT) * app->host.canvas.stride + x]
                    & 0xffffffu) == pixel);
            int sx = (int)(((uint64_t)(2 * x + 1) * surface->w) / (2 * frame->width));
            int sy = (int)(((uint64_t)(2 * (y + RENDER_BAR_HEIGHT) + 1) * surface->h) /
                           (2 * (uint32_t)app->host.canvas.height));
            Uint8 r, g, b, a;
            assert(SDL_ReadSurfacePixel(surface, sx, sy, &r, &g, &b, &a));
            assert((((uint32_t)r << 16) | ((uint32_t)g << 8) | b) == pixel);
        }
    }
    free(expected);
    sb_view_destroy(view);
}
static void capture(render_window *app, const char *directory, const char *name) {
    if (!directory) return;
    char path[1024];
    int n = snprintf(path, sizeof path, "%s/%s.bmp", directory, name);
    assert(n > 0 && (size_t)n < sizeof path);
    assert(SDL_SaveBMP(SDL_GetWindowSurface(app->window), path));
}
static void wheel(render_window *app, float y) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.windowID = SDL_GetWindowID(app->window);
    event.wheel.y = y;
    assert(render_window_dispatch(app, &event));
}
static void key(render_window *app, SDL_Scancode code) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = SDL_GetWindowID(app->window);
    event.key.scancode = code;
    switch (code) {
    case SDL_SCANCODE_HOME: event.key.key = SDLK_HOME; break;
    case SDL_SCANCODE_END: event.key.key = SDLK_END; break;
    case SDL_SCANCODE_UP: event.key.key = SDLK_UP; break;
    case SDL_SCANCODE_DOWN: event.key.key = SDLK_DOWN; break;
    case SDL_SCANCODE_PAGEUP: event.key.key = SDLK_PAGEUP; break;
    case SDL_SCANCODE_PAGEDOWN: event.key.key = SDLK_PAGEDOWN; break;
    default: assert(!"unsupported test key");
    }
    assert(render_window_dispatch(app, &event));
}
int renderer_window_test(const char *helper, const char *fixture, const char *directory) {
    size_t length = 0;
    unsigned char *html = render_load_file(fixture, &length);
    assert(html && length);
    SDL_SetMainReady();
    assert(SDL_Init(SDL_INIT_VIDEO));
    render_window app = {0};
    assert(render_window_open(&app, helper, html, length, 3000));
    await_frame(&app);
    compare(&app, html, length);
    capture(&app, directory, "renderer-initial");

    assert(SDL_SetWindowSize(app.window, 320, 240) && SDL_SyncWindow(app.window));
    SDL_Event resized = {0};
    resized.type = SDL_EVENT_WINDOW_RESIZED;
    resized.window.windowID = SDL_GetWindowID(app.window);
    resized.window.data1 = 320;
    resized.window.data2 = 240;
    assert(render_window_dispatch(&app, &resized));
    await_frame(&app);
    assert(app.frame.document_height > app.frame.height + 120);
    compare(&app, html, length);
    capture(&app, directory, "renderer-resize");
    wheel(&app, -1);
    assert(app.scroll == 40);
    await_frame(&app);
    compare(&app, html, length);
    capture(&app, directory, "renderer-scroll");

    key(&app, SDL_SCANCODE_HOME);
    uint32_t before = app.id;
    wheel(&app, -1);
    wheel(&app, -1);
    wheel(&app, -1);
    assert(app.id > before && app.scroll == 120);
    await_frame(&app);
    assert(app.frame.id == app.id && app.frame.scroll == 120);
    compare(&app, html, length);
    capture(&app, directory, "renderer-latest");

    SDL_SetEventEnabled(app.wake_event, false);
    key(&app, SDL_SCANCODE_HOME);
    assert(app.scroll == 0);
    await_frame(&app);
    assert(app.frame.id == app.id && app.frame.scroll == 0);
    compare(&app, html, length);
    capture(&app, directory, "renderer-wake-fallback");
    SDL_SetEventEnabled(app.wake_event, true);

    /* Same-direction wheel movement retains the active frame while tracking
     * the latest target. The first completion is published before catch-up. */
    wheel(&app, -1);
    uint32_t active_id = app.id;
    assert(app.loading && app.scroll == 40);
    wheel(&app, -1);
    wheel(&app, -1);
    assert(app.id == active_id && app.scroll == 120);
    uint64_t intermediate_deadline = SDL_GetTicks() + 10000;
    while (app.frame.scroll != 40 && SDL_GetTicks() < intermediate_deadline)
        assert(render_window_step(&app, 25));
    assert(app.frame.scroll == 40 && app.frame.id == active_id && app.loading && app.scroll == 120);
    await_frame(&app);
    assert(app.frame.scroll == 120 && app.frame.id == app.id);
    compare(&app, html, length);
    key(&app, SDL_SCANCODE_HOME);
    await_frame(&app);
    assert(app.scroll == 0);

    /* Fractional notches accumulate without discarding half-pixels. */
    wheel(&app, -0.0625f);
    assert(app.scroll == 2);
    wheel(&app, -0.0625f);
    assert(app.scroll == 5);
    await_frame(&app);
    compare(&app, html, length);

    uint32_t max_scroll = app.frame.document_height > app.frame.height ?
                          app.frame.document_height - app.frame.height : 0;
    key(&app, SDL_SCANCODE_END);
    assert(app.scroll == max_scroll);
    await_frame(&app);
    compare(&app, html, length);
    key(&app, SDL_SCANCODE_PAGEUP);
    assert(app.scroll == (max_scroll > app.frame.height ? max_scroll - app.frame.height : 0));
    await_frame(&app);
    uint32_t after_up = app.scroll;
    key(&app, SDL_SCANCODE_PAGEDOWN);
    assert(app.scroll == (after_up + app.frame.height < max_scroll ? after_up + app.frame.height : max_scroll));
    await_frame(&app);
    key(&app, SDL_SCANCODE_HOME);
    key(&app, SDL_SCANCODE_DOWN);
    assert(app.scroll == (max_scroll < 40 ? max_scroll : 40));
    key(&app, SDL_SCANCODE_UP);
    assert(app.scroll == 0);
    await_frame(&app);
    compare(&app, html, length);

    /* A larger viewport must correct an old end position against new layout. */
    key(&app, SDL_SCANCODE_END);
    await_frame(&app);
    assert(app.scroll == max_scroll && max_scroll > 0);
    uint32_t old_id = app.id;
    assert(SDL_SetWindowSize(app.window, 800, 600) && SDL_SyncWindow(app.window));
    resized.window.data1 = 800;
    resized.window.data2 = 600;
    assert(render_window_dispatch(&app, &resized));
    await_frame(&app);
    uint32_t new_max = app.frame.document_height > app.frame.height ?
                       app.frame.document_height - app.frame.height : 0;
    assert(app.id > old_id && new_max == 0 && app.scroll == new_max && app.frame.scroll == new_max);
    compare(&app, html, length);
    capture(&app, directory, "renderer-corrected");
    SDL_Event close = {0};
    close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    close.window.windowID = SDL_GetWindowID(app.window);
    assert(!render_window_dispatch(&app, &close));
    render_window_close(&app);
    SDL_Quit();
    free(html);
    puts("renderer window passed");
    return 0;
}

#ifndef SB_RENDER_XPC
int main(int argc, char **argv) {
    assert((argc == 3 || argc == 4) && argv[1][0] == '/');
    return renderer_window_test(argv[1], argv[2], argc == 4 ? argv[3] : NULL);
}
#endif
