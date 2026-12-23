#ifndef SB_RENDERER_WINDOW_H
#define SB_RENDERER_WINDOW_H

#include "queue.h"
#include <srvrui_sdl3.h>

enum { RENDER_BAR_HEIGHT = 44 };

typedef struct {
    SDL_Window *window;
    SDL_WindowID window_id;
    uint32_t wake_event;
    struct srvrui_sdl3 host;
    struct desk_ui ui;
    struct desk_button button;
    render_queue *queue;
    const void *html;
    size_t length;
    char *path;
    unsigned char *owned;
    render_source candidate;
    render_frame frame;
    uint32_t id, scroll;
    double wheel;
    int status;
    bool loading, dirty, failed, correcting, scrolling, reloading;
} render_window;

/* Caller owns SDL video and a stable app address. Close even after partial
 * initialization. The memory-only host borrows immutable HTML until close. */
bool render_window_open(render_window *app, const char *helper, const void *html,
                        size_t length, int timeout_ms);
/* File host takes ownership of initial malloc-owned bytes even on failure.
 * It copies the selected path for explicit reloads in the parent process. */
bool render_window_open_file(render_window *app, const char *helper, const char *path,
                             unsigned char *html, size_t length, int timeout_ms);
bool render_window_dispatch(render_window *app, const SDL_Event *event);
bool render_window_step(render_window *app, int wait_ms);
void render_window_close(render_window *app);

#endif
