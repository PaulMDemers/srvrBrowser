#ifndef SB_SITE_WINDOW_HELPERS_H
#define SB_SITE_WINDOW_HELPERS_H
#include "viewer.h"
#include "core/internal.h"
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static inline void capture(viewer *v, const char *dir, const char *label) {
    assert(!viewer_present(v));
    printf("%s path=%s height=%d scroll=%d status=%s\n", label, sb_site_path(v->site),
           sb_view_height(v->view), v->viewport.vertical.offset, sb_site_message(v->site));
    if (!dir) return;
    char path[1024];
    int n = snprintf(path, sizeof(path), "%s/%s.bmp", dir, label);
    assert(n > 0 && (size_t)n < sizeof(path));
    assert(SDL_SaveBMP(SDL_GetWindowSurface(v->window), path));
}

static inline void key(viewer *v, SDL_Scancode code, SDL_Keymod mod) {
    SDL_Event e = {0};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.windowID = SDL_GetWindowID(v->window);
    e.key.scancode = code;
    e.key.mod = mod;
    assert(!viewer_dispatch(v, &e));
}

static inline void click(viewer *v, int x, int y) {
    SDL_Event e = {0};
    e.button.windowID = SDL_GetWindowID(v->window);
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x * v->host.coordinate_scale;
    e.button.y = y * v->host.coordinate_scale;
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    assert(!viewer_dispatch(v, &e));
    e.type = SDL_EVENT_MOUSE_BUTTON_UP;
    assert(!viewer_dispatch(v, &e));
}

static inline void selected(viewer *app, const char *expected) {
    size_t n;
    const char *slice = sb_view_selection(app->view, &n);
    assert(slice && n == strlen(expected) && !memcmp(slice, expected, n));
}

static inline void drag(viewer *app, int x, int y, int to_x, int to_y) {
    SDL_Event e = {0};
    float scale = app->host.coordinate_scale;
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.windowID = SDL_GetWindowID(app->window);
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x * scale;
    e.button.y = y * scale;
    assert(!viewer_dispatch(app, &e));
    SDL_Event move = {0};
    move.type = SDL_EVENT_MOUSE_MOTION;
    move.motion.windowID = e.button.windowID;
    move.motion.state = SDL_BUTTON_LMASK;
    move.motion.x = to_x * scale;
    move.motion.y = to_y * scale;
    assert(!viewer_dispatch(app, &move));
    e.type = SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.x = move.motion.x;
    e.button.y = move.motion.y;
    assert(!viewer_dispatch(app, &e));
}

static inline void resize(viewer *v, int w, int h) {
    assert(SDL_SetWindowSize(v->window, w, h) && SDL_SyncWindow(v->window));
    for (int i = 0; i < 60; ++i) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) assert(!viewer_dispatch(v, &e));
        if (v->host.canvas.width == w && v->host.canvas.height == h) return;
        SDL_Delay(5);
    }
    assert(0);
}

static inline const sb_command *find(sb_view *v, sb_op kind, const char *text) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        sb_command *cmd = &v->layout.commands[i];
        if (cmd->op == kind && (!text || !strcmp(cmd->text, text))) return cmd;
    }
    return NULL;
}

#endif
