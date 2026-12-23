#include "viewer.h"
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void send_event(viewer *v, SDL_Event event) {
    assert(!viewer_dispatch(v, &event));
    assert(!viewer_present(v));
}

static void key(viewer *v, SDL_Scancode code, SDL_Keymod mod) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = SDL_GetWindowID(v->window);
    event.key.scancode = code;
    event.key.mod = mod;
    send_event(v, event);
}

static void button(viewer *v, int x, int y, bool down) {
    SDL_Event event = {0};
    event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.windowID = SDL_GetWindowID(v->window);
    event.button.x = x * v->host.coordinate_scale;
    event.button.y = y * v->host.coordinate_scale;
    send_event(v, event);
}

static void capture(viewer *v, const char *dir, const char *name) {
    if (!dir) return;
    char path[1024];
    int n = snprintf(path, sizeof(path), "%s/%s.bmp", dir, name);
    assert(n > 0 && (size_t)n < sizeof(path));
    assert(SDL_SaveBMP(SDL_GetWindowSurface(v->window), path));
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer v;
    assert(!viewer_open(&v, argv[1], 2));
    assert(SDL_SetWindowSize(v.window, 320, 240) && SDL_SyncWindow(v.window));
    for (unsigned i = 0; i < 50 && v.host.canvas.width != 320; ++i) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) assert(!viewer_dispatch(&v, &e));
        SDL_Delay(5);
    }
    assert(v.host.canvas.width == 320 && v.host.canvas.height == 240);
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(v.window);
    send_event(&v, focus);
    capture(&v, dir, "harbour");
    key(&v, SDL_SCANCODE_TAB, 0);
    size_t first = sb_view_focused_link(v.view);
    assert(first && !strcmp(sb_view_link_href(v.view, first), "#light"));
    assert(v.viewport.vertical.offset == 0);
    int y = sb_view_link_y(v.view, first);
    assert(sb_view_link_at(v.view, 25, y + 22) == first);
    assert(v.host.canvas.pixels[2 * y * v.host.canvas.stride + 2 * 25] == 0xffdc77);
    capture(&v, dir, "focused");
    key(&v, SDL_SCANCODE_TAB, 0);
    assert(!strcmp(sb_view_link_href(v.view, sb_view_focused_link(v.view)), "#market"));
    key(&v, SDL_SCANCODE_TAB, SDL_KMOD_SHIFT);
    assert(sb_view_focused_link(v.view) == first);
    key(&v, SDL_SCANCODE_RETURN, 0);
    int end = v.viewport.vertical.offset;
    assert(end > 0 && end == sb_view_height(v.view) - 240);
    capture(&v, dir, "lighthouse");
    key(&v, SDL_SCANCODE_HOME, 0);
    key(&v, SDL_SCANCODE_DOWN, 0);
    assert(v.viewport.vertical.offset == 32);
    int second_line = y + 22 - 32;
    button(&v, 25, second_line, true);
    button(&v, 0, 0, false);
    assert(v.viewport.vertical.offset == 32);
    button(&v, 25, second_line, true);
    focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    send_event(&v, focus);
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    send_event(&v, focus);
    button(&v, 25, second_line, false);
    assert(v.viewport.vertical.offset == 32);
    button(&v, 25, second_line, true);
    button(&v, 25, second_line, false);
    assert(v.viewport.vertical.offset == end);
    key(&v, SDL_SCANCODE_TAB, SDL_KMOD_SHIFT);
    assert(!strcmp(sb_view_link_href(v.view, sb_view_focused_link(v.view)), "#top"));
    key(&v, SDL_SCANCODE_RETURN, 0);
    assert(!v.viewport.vertical.offset);
    printf("driver=%s wrapped link and keyboard both reached %d, returned to top\n",
           SDL_GetCurrentVideoDriver(), end);
    viewer_close(&v);
    return 0;
}
