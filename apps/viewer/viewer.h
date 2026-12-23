#ifndef SB_VIEWER_H
#define SB_VIEWER_H
#include <srvrui_sdl3.h>
#include <srvr_browser/srvrui.h>
#include <srvr_browser/site.h>
#include <srvr_browser/accessibility.h>
#include <srvros/desk_graphics.h>
#include <srvros/desk_popup.h>
#include <srvros/desk_searchbar.h>

enum { VIEWER_INITIAL_WIDTH = 800, VIEWER_INITIAL_HEIGHT = 600 };

typedef struct {
    sb_view *view;
    SDL_Window *window;
#ifdef SB_APPKIT
    void *mac_window;
    bool mac_refreshing;
    /* Native actions may run synchronously while SDL waits for input. */
    int (*mac_before_action)(void *context);
    void *mac_action_context;
#endif
    struct desk_ui ui;
    struct desk_viewport viewport;
    struct desk_graphics page;
    struct srvrui_sdl3 host;
    bool dirty, quit, loading, retry;
#ifdef SB_LOOPBACK
    struct sb_curl *transport;
    bool curl_initialized;
    int last_action;
    char last_href[4097];
#endif
    char form_notice[96];
    int paint_error;
    size_t pressed_target, space_target, editing;
    bool field_drag, preediting, reveal_field, field_input;
    bool selecting, dragged;
    int press_x, press_y;
    size_t selection_start;
    struct desk_popup picker;
    size_t picker_target;
    struct desk_searchbar find;
    bool finding, no_match;
    int query_scroll;
    SDL_Cursor *hand, *ibeam;
    sb_site *site;
    int root_fd;
    struct desk_button navigation[3];
} viewer;

#ifdef SB_CORETEXT
int viewer_draw_native_query(viewer *app);
int viewer_draw_native_picker(viewer *app);
void viewer_hit_native_query(viewer *app, const SDL_Event *event);
#endif
int viewer_coordinate(viewer *app, float value);
void viewer_picker_open(viewer *app);
void viewer_picker_cancel(viewer *app);
bool viewer_picker_event(viewer *app, const SDL_Event *event);
bool viewer_picker_step(viewer *app, SDL_Scancode code);
int viewer_field_sync(viewer *app);
void viewer_cancel_preedit(viewer *app);
bool viewer_field_event(viewer *app, const SDL_Event *event);
/* Hosts with their own loader may initialize a view, populate it, then
 * open the window. Always call viewer_close, including after a failure. */
int viewer_init_view(viewer *app);
int viewer_open_window(viewer *app, unsigned density);
/* Resync viewport geometry after the host publishes an updated layout. */
int viewer_refresh_page(viewer *app);
int viewer_open(viewer *app, const char *path, unsigned density);
int viewer_open_site(viewer *app, const char *root, const char *path, unsigned density);
#ifdef SB_LOOPBACK
int viewer_open_loopback(viewer *app, unsigned port, const char *ca_file, const char *path, unsigned density);
int viewer_pump(viewer *app);
#endif
int viewer_dispatch(viewer *app, const SDL_Event *event);
/* One action per call. Text and option apply only to edit and choose. */
int viewer_ax_action(viewer *app, sb_ax_handle handle, unsigned action,
                     const char *text, size_t option);
int viewer_present(viewer *app);
void viewer_close(viewer *app);
#endif
