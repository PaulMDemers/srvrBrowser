#include "site_window_helpers.h"

static void input(viewer *app, const char *text) {
    SDL_Event e = {0};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.windowID = SDL_GetWindowID(app->window);
    e.text.text = text;
    assert(!viewer_dispatch(app, &e));
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    assert(!viewer_open_site(&app, argv[1], "index.html", 2));
    resize(&app, 320, 360);
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(app.window);
    assert(!viewer_dispatch(&app, &focus));
    key(&app, SDL_SCANCODE_END, 0);
    const sb_command *start = find(app.view, SB_TEXT, "observation");
    const sb_command *end = find(app.view, SB_TEXT, "key");
    int dy = app.page.frame.y - app.viewport.vertical.offset + 2;
    assert(start && end && start->link && end->link == start->link);
    drag(&app, start->x + 1, start->y + dy, end->x + end->w - 1, end->y + dy);
    assert(!strcmp(sb_site_path(app.site), "index.html") && !sb_view_focused_link(app.view));
    selected(&app, "observation key");
    capture(&app, dir, "selected-link");
    /* Never write to the user's clipboard during a native window run. */
    if (!strcmp(SDL_GetCurrentVideoDriver(), "dummy")) {
        key(&app, SDL_SCANCODE_C, SDL_KMOD_CTRL);
        char *text = SDL_GetClipboardText();
        assert(text && !strcmp(text, "observation key"));
        SDL_free(text);
    }
    resize(&app, 800, 600);
    selected(&app, "observation key");
    key(&app, SDL_SCANCODE_A, SDL_KMOD_GUI);
    selected(&app, sb_view_text(app.view));
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    assert(!sb_view_selection(app.view, NULL));
    key(&app, SDL_SCANCODE_F, SDL_KMOD_GUI);
    assert(app.finding && app.host.text_active);
    input(&app, "ridge");
    selected(&app, "ridge");
    int first = sb_view_selection_y(app.view);
    assert(first > 0);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(sb_view_selection_y(app.view) > first);
    capture(&app, dir, "find-wide");
    key(&app, SDL_SCANCODE_RETURN, SDL_KMOD_SHIFT);
    assert(sb_view_selection_y(app.view) == first);
    resize(&app, 320, 360);
    selected(&app, "ridge");
    int narrow_first = sb_view_selection_y(app.view);
    int y = narrow_first - app.viewport.vertical.offset;
    assert(y >= 0 && y + 22 <= app.page.frame.h);
    const struct desk_rect next = app.find.next.frame, previous = app.find.previous.frame;
    click(&app, next.x + 8, next.y + 12);
    assert(sb_view_selection_y(app.view) > narrow_first);
    click(&app, previous.x + 8, previous.y + 12);
    selected(&app, "ridge");
    assert(sb_view_selection_y(app.view) == narrow_first);
    click(&app, app.find.query.frame.x + 10, app.find.query.frame.y + 10);
    key(&app, SDL_SCANCODE_A, SDL_KMOD_GUI);
    input(&app, "TOMORROW");
    selected(&app, "tomorrow");
    assert(app.viewport.vertical.offset > 0);
    capture(&app, dir, "find-narrow");
    struct desk_rect check = app.find.match_case.button.frame;
    click(&app, check.x + 8, check.y + 12);
    assert(app.find.match_case.checked && app.no_match && !sb_view_selection(app.view, NULL));
    capture(&app, dir, "find-miss");
    click(&app, check.x + 8, check.y + 12);
    assert(!app.no_match);
    selected(&app, "tomorrow");
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    assert(!app.finding && !app.host.text_active);
    key(&app, SDL_SCANCODE_HOME, 0);
    key(&app, SDL_SCANCODE_G, SDL_KMOD_GUI);
    assert(app.viewport.vertical.offset > 0);
    key(&app, SDL_SCANCODE_F, SDL_KMOD_CTRL);
    struct desk_rect close = app.find.close.frame;
    click(&app, close.x + 10, close.y + 10);
    assert(!app.finding);
    key(&app, SDL_SCANCODE_TAB, 0);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!strcmp(sb_site_path(app.site), "key.html"));
    assert(!sb_view_selection(app.view, NULL));
    viewer_close(&app);
    return 0;
}
