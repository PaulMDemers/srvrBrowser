#include "site_window_helpers.h"
#include <errno.h>
#include <stdlib.h>

/* Pump network and window events without entering the host's blocking loop. */
static void pump_once(viewer *app) {
    SDL_Event event;
    while (SDL_PollEvent(&event))
        assert(!viewer_dispatch(app, &event));
    assert(!viewer_pump(app));
}
static void wait_idle(viewer *app) {
    Uint64 deadline = SDL_GetTicks() + 10000;
    do {
        pump_once(app);
        if (!app->loading)
            return;
        SDL_Delay(2);
    } while (SDL_GetTicks() < deadline);
    assert(!"timed out waiting for HTTPS page");
}
static void pump_for(viewer *app, Uint64 ms) {
    Uint64 deadline = SDL_GetTicks() + ms;
    do {
        pump_once(app);
        SDL_Delay(2);
    } while (SDL_GetTicks() < deadline);
}
static void focus_window(viewer *app) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    event.window.windowID = SDL_GetWindowID(app->window);
    assert(!viewer_dispatch(app, &event));
}
static void click_text(viewer *app, const char *text) {
    const sb_command *command = find(app->view, SB_TEXT, text);
    assert(command && command->link);
    if (command->y < app->viewport.vertical.offset ||
        command->y >= app->viewport.vertical.offset + app->page.frame.h) {
        desk_scrollbar_set(&app->viewport.vertical, command->y);
        app->dirty = true;
    }
    int x = app->page.frame.x + command->x + 1;
    int y = app->page.frame.y + command->y - app->viewport.vertical.offset + 1;
    assert(x >= app->page.frame.x && x < app->page.frame.x + app->page.frame.w);
    assert(y >= app->page.frame.y && y < app->page.frame.y + app->page.frame.h);
    click(app, x, y);
}
static void click_third_button(viewer *app) {
    struct desk_rect r = app->navigation[2].frame;
    assert(app->navigation[2].enabled && r.w > 0 && r.h > 0);
    click(app, r.x + r.w / 2, r.y + r.h / 2);
}
static void assert_index(viewer *app) {
    assert(!strcmp(sb_view_title(app->view), "Local HTTPS"));
    assert(!strcmp(sb_site_path(app->site), "book/index.html"));
    assert(find(app->view, SB_IMAGE, NULL));
    assert(find(app->view, SB_TEXT, "Slow") && find(app->view, SB_TEXT, "Retry"));
}
int main(int argc, char **argv) {
    char *end;
    unsigned long port;
    const char *dir;
    viewer app;
    assert(argc == 3 || argc == 4);
    errno = 0;
    port = strtoul(argv[1], &end, 10);
    assert(!errno && end != argv[1] && !*end && port > 0 && port <= 65535);
    dir = argc == 4 ? argv[3] : NULL;
    assert(!viewer_open_loopback(&app, (unsigned)port, argv[2], "/start", 2));
    wait_idle(&app);
    assert_index(&app);
    assert(!app.retry && !*sb_site_message(app.site));
    capture(&app, dir, "https-success");

    /* Keyboard navigation remains responsive while a slow request runs. */
    focus_window(&app);
    key(&app, SDL_SCANCODE_TAB, 0);
    const sb_command *slow = find(app.view, SB_TEXT, "Slow");
    assert(slow && slow->link && sb_view_focused_link(app.view) == slow->link);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(app.loading);
    pump_for(&app, 100);
    assert(app.loading);
    capture(&app, dir, "https-loading");
    resize(&app, 500, 380);
    focus_window(&app);
    int original_zoom = sb_view_zoom(app.view);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) > original_zoom && app.loading);
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    pump_once(&app);
    assert(!app.loading);
    assert_index(&app);

    /* A pointer-started request can be stopped using the third toolbar button. */
    focus_window(&app);
    click_text(&app, "Slow");
    assert(app.loading);
    pump_for(&app, 100);
    assert(app.loading);
    click_third_button(&app);
    pump_once(&app);
    assert(!app.loading);
    assert_index(&app);

    /* A failed 503 navigation preserves the page; Retry targets the failure. */
    focus_window(&app);
    click_text(&app, "Retry");
    wait_idle(&app);
    assert(app.retry && *sb_site_message(app.site));
    assert_index(&app);
    capture(&app, dir, "https-error");
    click_third_button(&app);
    wait_idle(&app);
    assert(!app.retry && !strcmp(sb_view_title(app.view), "Recovered"));
    assert(!strcmp(sb_site_path(app.site), "retry"));
    capture(&app, dir, "https-retry");

    /* Back returns to the successful page, not either canceled request. */
    assert(app.navigation[0].enabled);
    struct desk_rect back = app.navigation[0].frame;
    click(&app, back.x + back.w / 2, back.y + back.h / 2);
    wait_idle(&app);
    assert_index(&app);
    viewer_close(&app);
    puts("HTTPS window checks passed");
    return 0;
}
