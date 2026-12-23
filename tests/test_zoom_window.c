#include "site_window_helpers.h"

static void focus(viewer *app) {
    SDL_Event e = {0};
    e.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    e.window.windowID = SDL_GetWindowID(app->window);
    assert(!viewer_dispatch(app, &e));
}

int main(int argc, char **argv) {
    assert(argc == 3 || argc == 4);
    const char *dir = argc == 4 ? argv[3] : NULL;
    viewer app;
    assert(!viewer_open(&app, argv[1], 2));
    focus(&app);
    assert(find(app.view, SB_TEXT, "observatory")->font_size == 32);
    assert(find(app.view, SB_TEXT, "Before")->font_size == 23);
    assert(find(app.view, SB_TEXT, "At")->font_size == 32);
    assert(find(app.view, SB_TEXT, "lobby")->font_size == 18);
    capture(&app, dir, "observatory");
    int original = sb_view_height(app.view);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI | SDL_KMOD_SHIFT);
    key(&app, SDL_SCANCODE_KP_PLUS, SDL_KMOD_CTRL);
    assert(sb_view_zoom(app.view) == 125 && sb_view_height(app.view) > original);
    assert(!strcmp(SDL_GetWindowTitle(app.window), "At the observatory (125%)"));
    assert(app.view->parses == 1 && app.viewport.vertical.offset == 0);
    capture(&app, dir, "observatory-125");
    resize(&app, 320, 360);
    key(&app, SDL_SCANCODE_F, SDL_KMOD_GUI);
    SDL_Event query = {0};
    query.type = SDL_EVENT_TEXT_INPUT;
    query.text.windowID = SDL_GetWindowID(app.window);
    query.text.text = "mountain";
    assert(!viewer_dispatch(&app, &query));
    assert(app.finding && !app.no_match && app.viewport.vertical.offset > 0);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 150 && app.finding && app.host.text_active);
    int selected = sb_view_selection_y(app.view) - app.viewport.vertical.offset;
    assert(selected >= 0 && selected < app.page.frame.h);
    assert(!strcmp(app.find.text.data, "mountain"));
    capture(&app, dir, "observatory-find");
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    key(&app, SDL_SCANCODE_MINUS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 125 && sb_view_selection_y(app.view) > 0);
    key(&app, SDL_SCANCODE_END, 0);
    const sb_command *back = find(app.view, SB_TEXT, "Back");
    assert(back && back->link);
    click(&app, back->x + 2, back->y - app.viewport.vertical.offset + 2);
    assert(app.viewport.vertical.offset == sb_view_fragment_y(app.view, "#top"));
    key(&app, SDL_SCANCODE_0, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 100 && !strcmp(SDL_GetWindowTitle(app.window), "At the observatory"));
    resize(&app, 800, 600);
    assert(sb_view_height(app.view) == original && app.view->parses == 1);
    viewer_close(&app);

    assert(!viewer_open_site(&app, argv[2], "index.html", 2));
    focus(&app);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(app.page.frame.y == 44 && sb_view_zoom(app.view) == 125);
    capture(&app, dir, "almanac-125");
    key(&app, SDL_SCANCODE_TAB, 0);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!strcmp(sb_site_path(app.site), "key.html") && sb_view_zoom(app.view) == 125);
    key(&app, SDL_SCANCODE_LEFTBRACKET, SDL_KMOD_GUI);
    assert(!strcmp(sb_site_path(app.site), "index.html") && sb_view_zoom(app.view) == 125);
    key(&app, SDL_SCANCODE_KP_0, SDL_KMOD_CTRL);
    assert(sb_view_zoom(app.view) == 100);
    viewer_close(&app);
    return 0;
}
