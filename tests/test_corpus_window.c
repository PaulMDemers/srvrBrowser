#include "site_window_helpers.h"

static void check_stations(viewer *app, bool side_by_side) {
    const sb_command *left = find(app->view, SB_TEXT, "Quarry");
    const sb_command *right = find(app->view, SB_TEXT, "Orchard");
    assert(left && right && left->text_offset < right->text_offset);
    if (side_by_side) assert(left->x + left->w < right->x && left->y == right->y);
    else assert(left->x == right->x && left->y + left->h < right->y);
    const sb_command *draw = find(app->view, SB_TEXT, "Draw");
    const sb_command *read = find(app->view, SB_TEXT, "Read");
    assert(draw && read && draw->link && read->link && draw->link != read->link);
    assert(sb_view_link_at(app->view, draw->x, draw->y) == draw->link);
    assert(sb_view_link_at(app->view, read->x, read->y) == read->link);
}

static void compare_stations(viewer *app, const char *dir) {
    unsigned parses = app->view->parses;
    check_stations(app, false);
    resize(app, 800, 600);
    check_stations(app, true);
    capture(app, dir, "almanac-row");
    const sb_command *a = find(app->view, SB_TEXT, "Draw");
    const sb_command *b = find(app->view, SB_TEXT, "gate");
    assert(a && b && a->y > b->y && app->viewport.vertical.offset == 0);
    int top = app->page.frame.y;
    drag(app, a->x + 1, top + a->y + 2, b->x + b->w - 1, top + b->y + 2);
    const char *phrase = "Draw the ridge\nOrchard gate";
    selected(app, phrase);
    capture(app, dir, "almanac-across");
    resize(app, 600, 600);
    check_stations(app, true);
    resize(app, 599, 600);
    check_stations(app, false);
    selected(app, phrase);
    resize(app, 800, 600);
    key(app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    key(app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app->view) == 125);
    check_stations(app, true);
    selected(app, phrase);
    key(app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app->view) == 150);
    check_stations(app, false);
    selected(app, phrase);
    key(app, SDL_SCANCODE_0, SDL_KMOD_GUI);
    key(app, SDL_SCANCODE_ESCAPE, 0);
    assert(app->view->parses == parses && !sb_view_selection(app->view, NULL));
    key(app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused_link(app->view) == find(app->view, SB_TEXT, "Draw")->link);
    key(app, SDL_SCANCODE_TAB, 0);
    const sb_command *read = find(app->view, SB_TEXT, "Read");
    assert(sb_view_focused_link(app->view) == read->link);
    click(app, read->x + 1, top + read->y + 1);
    assert(!strcmp(sb_site_path(app->site), "key.html"));
    key(app, SDL_SCANCODE_LEFTBRACKET, SDL_KMOD_GUI);
    assert(!strcmp(sb_site_path(app->site), "stations.html"));
    check_stations(app, true);
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    assert(!viewer_open_site(&app, argv[1], "index.html", 2));
    assert(!strcmp(SDL_GetWindowTitle(app.window), "The quiet hour / Night Almanac"));
    capture(&app, dir, "almanac");
    int wide = sb_view_height(app.view);
    resize(&app, 320, 360);
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(app.window);
    assert(!viewer_dispatch(&app, &focus));
    assert(sb_view_height(app.view) > wide);
    key(&app, SDL_SCANCODE_PAGEDOWN, 0);
    assert(app.viewport.vertical.offset > 0);
    key(&app, SDL_SCANCODE_END, 0);
    assert(app.viewport.vertical.offset == sb_view_height(app.view) - app.page.frame.h);
    capture(&app, dir, "almanac-list");
    const sb_command *word = find(app.view, SB_TEXT, "observation");
    assert(word && word->link);
    click(&app, word->x + 1, word->y - app.viewport.vertical.offset + app.page.frame.y + 1);
    assert(!strcmp(sb_site_path(app.site), "key.html"));
    assert(!app.viewport.vertical.offset);
    capture(&app, dir, "almanac-key");
    key(&app, SDL_SCANCODE_TAB, 0);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!strcmp(sb_site_path(app.site), "stations.html"));
    resize(&app, 550, 490);
    capture(&app, dir, "almanac-stations");
    compare_stations(&app, dir);
    resize(&app, 550, 490);
    key(&app, SDL_SCANCODE_TAB, 0);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!strcmp(sb_site_path(app.site), "index.html"));
    int offset = sb_view_fragment_y(app.view, "#method");
    assert(offset > 0 && sb_site_scroll(app.site) == offset);
    assert(app.viewport.vertical.offset > 0);
    key(&app, SDL_SCANCODE_HOME, 0);
    assert(!app.viewport.vertical.offset);
    viewer_close(&app);
    return 0;
}
