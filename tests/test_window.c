#include "viewer.h"
#include "core/internal.h"
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

/* Run on SDL's dummy driver in CTest, or with a native driver and an
 * optional capture directory for a repeatable window acceptance run. */
static void drain(viewer *app) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) assert(viewer_dispatch(app, &e) == 0);
    assert(!app->quit && viewer_present(app) == 0);
}

static void size(viewer *app, int width, int height) {
    assert(SDL_SetWindowSize(app->window, width, height));
    assert(SDL_SyncWindow(app->window));
    for (int i = 0; i < 50; ++i) {
        drain(app);
        if (app->host.canvas.width == width && app->host.canvas.height == height) return;
        SDL_Delay(10);
    }
    fprintf(stderr, "Wanted %dx%d, got %dx%d\n", width, height,
            app->host.canvas.width, app->host.canvas.height);
    assert(0);
}

static void capture(viewer *app, const char *dir, const char *label) {
    struct desk_canvas *c = &app->host.canvas;
    printf("%s %dx%d @%ux height=%d scroll=%d\n", label, c->width, c->height,
           desk_canvas_scale(c), sb_view_height(app->view), app->viewport.vertical.offset);
    assert(!app->dirty);
    /* Compare the entire host backing with an independent offscreen replay. */
    int stride = desk_canvas_pixel_width(c);
    size_t bytes = (size_t)stride * desk_canvas_pixel_height(c) * sizeof(uint32_t);
    uint32_t *pixels = malloc(bytes);
    struct desk_canvas offscreen;
    assert(pixels && !desk_canvas_init_scaled(&offscreen, pixels, c->width, c->height,
                                             stride, desk_canvas_scale(c)));
    assert(!sb_srvrui_paint(app->view, &offscreen, offscreen.clip, app->viewport.vertical.offset));
    assert(c->stride == stride && !memcmp(pixels, c->pixels, bytes));
    free(pixels);
    if (!dir) return;
    char path[1024];
    int n = snprintf(path, sizeof(path), "%s/%s-%ux.bmp", dir, label, desk_canvas_scale(c));
    assert(n > 0 && (size_t)n < sizeof(path));
    assert(SDL_SaveBMP(SDL_GetWindowSurface(app->window), path));
}

static void input(viewer *app, SDL_Scancode key, float wheel, int expected) {
    SDL_Event event = {0};
    if (key) {
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.windowID = SDL_GetWindowID(app->window);
        event.key.scancode = key;
        event.key.down = true;
    } else {
        event.type = SDL_EVENT_MOUSE_WHEEL;
        event.wheel.windowID = SDL_GetWindowID(app->window);
        event.wheel.mouse_x = 80;
        event.wheel.mouse_y = 90;
        event.wheel.y = wheel;
    }
    assert(SDL_PushEvent(&event));
    drain(app);
    assert(app->viewport.vertical.offset == expected);
}

int main(int argc, char **argv) {
    assert(argc == 3 || argc == 4);
    viewer app;
    assert(viewer_open(&app, argv[1], 1) == 0);
    const char *dir = argc > 3 ? argv[3] : NULL;
    printf("driver=%s title=%s\n", SDL_GetCurrentVideoDriver(), SDL_GetWindowTitle(app.window));
    assert(!strcmp(SDL_GetWindowTitle(app.window), "Field Notes"));
    for (unsigned density = 1; density <= 2; ++density) {
        size(&app, 800, 600);
        if (density == 2) {
            assert(!srvrui_sdl3_set_density(&app.host, density));
            app.dirty = true;
            drain(&app);
        }
        assert(sb_view_height(app.view) == 421);
        capture(&app, dir, "wide");
        size(&app, 480, 320);
        capture(&app, dir, "medium");
        size(&app, 320, 240);
        assert(sb_view_height(app.view) == 443);
        capture(&app, dir, "narrow");
        unsigned reflows = app.view->reflows;
        SDL_Event window_event = {0};
        window_event.window.windowID = SDL_GetWindowID(app.window);
        window_event.type = SDL_EVENT_WINDOW_EXPOSED;
        assert(!viewer_dispatch(&app, &window_event) && app.dirty);
        assert(!viewer_present(&app));
        window_event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
        assert(!viewer_dispatch(&app, &window_event));
        input(&app, SDL_SCANCODE_DOWN, 0, 0);
        window_event.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
        assert(!viewer_dispatch(&app, &window_event));
        input(&app, 0, -1, 32);
        input(&app, 0, 1, 0);
        input(&app, SDL_SCANCODE_PAGEDOWN, 0, 203);
        capture(&app, dir, "bottom");
        input(&app, SDL_SCANCODE_DOWN, 0, 203);
        input(&app, SDL_SCANCODE_HOME, 0, 0);
        input(&app, SDL_SCANCODE_END, 0, 203);
        input(&app, SDL_SCANCODE_PAGEUP, 0, 0);
        input(&app, 0, -20, 203);
        assert(app.view->parses == 1 && app.view->reflows == reflows);
        size(&app, 320, 480);
        assert(app.viewport.vertical.offset == 0 && app.view->reflows == reflows);
    }
    SDL_Event close = {0};
    close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    close.window.windowID = SDL_GetWindowID(app.window);
    assert(!viewer_dispatch(&app, &close) && app.quit);
    viewer_close(&app);

    /* Reopen the viewer for an unrelated file with its own title, colors and flow. */
    assert(viewer_open(&app, argv[2], 2) == 0);
    assert(!strcmp(SDL_GetWindowTitle(app.window), "The night train"));
    size(&app, 800, 600);
    assert(app.host.canvas.pixels[0] == 0x261f40);
    int height = sb_view_height(app.view);
    capture(&app, dir, "story");
    size(&app, 320, 240);
    assert(sb_view_height(app.view) > height);
    input(&app, SDL_SCANCODE_END, 0, sb_view_height(app.view) - 240);
    capture(&app, dir, "story-bottom");
    viewer_close(&app);
    return 0;
}
