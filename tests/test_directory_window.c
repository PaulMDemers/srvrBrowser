#include "site_window_helpers.h"

static const char *words[] = {"quiet", "Station", "Observation", "Sketch"};
static const char *targets[] = {"index.html", "stations.html", "key.html", "index.html#method"};

static void check_entries(viewer *app, bool wide) {
    sb_view *v = app->view;
    const sb_command *links[4];
    for (int i = 0; i < 4; ++i) {
        const sb_command *c = links[i] = find(v, SB_TEXT, words[i]);
        assert(c && c->link && !strcmp(sb_view_link_href(v, c->link), targets[i]));
        assert(sb_view_link_at(v, c->x, c->y) == c->link);
        if (i) assert(c->text_offset > links[i - 1]->text_offset);
        if (wide && i % 2) {
            assert(c->x > links[i - 1]->x && c->y == links[i - 1]->y);
        } else if (i) assert(c->y > links[i - 1]->y);
    }
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    assert(!viewer_open_site(&app, argv[1], "stations.html", 2));
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(app.window);
    assert(!viewer_dispatch(&app, &focus));
    const sb_command *all = find(app.view, SB_TEXT, "All");
    assert(all && all->link);
    click(&app, all->x + 1, app.page.frame.y + all->y + 1);
    assert(!strcmp(sb_site_path(app.site), "directory.html"));
    unsigned parses = app.view->parses;
    check_entries(&app, true);
    capture(&app, dir, "directory");

    /* Moving down and left across the row break must respect source order. */
    const sb_command *start = find(app.view, SB_TEXT, "ridge.");
    const sb_command *end = find(app.view, SB_TEXT, "REFERENCE");
    assert(start && end && start->x > end->x && start->y < end->y);
    int top = app.page.frame.y;
    drag(&app, start->x + 1, top + start->y + 2, end->x + end->w - 1, top + end->y + 2);
    const char *selection = "ridge.\n03 / REFERENCE";
    selected(&app, selection);
    capture(&app, dir, "directory-range");
    resize(&app, 560, 600);
    check_entries(&app, true);
    resize(&app, 559, 600);
    check_entries(&app, false);
    selected(&app, selection);
    resize(&app, 800, 600);
    for (int i = 0; i < 3; ++i) key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 150);
    check_entries(&app, false);
    selected(&app, selection);
    key(&app, SDL_SCANCODE_0, SDL_KMOD_GUI);
    check_entries(&app, true);
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    resize(&app, 320, 400);
    check_entries(&app, false);
    capture(&app, dir, "directory-narrow");
    for (int i = 0; i < 4; ++i) {
        key(&app, SDL_SCANCODE_TAB, 0);
        const sb_command *link = find(app.view, SB_TEXT, words[i]);
        assert(sb_view_focused_link(app.view) == link->link);
        int y = link->y - app.viewport.vertical.offset;
        assert(y >= 0 && y + link->h <= app.page.frame.h);
    }
    int offset = app.viewport.vertical.offset;
    assert(offset > 0 && app.view->parses == parses);
    capture(&app, dir, "directory-focus");
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!strcmp(sb_site_path(app.site), "index.html") && app.viewport.vertical.offset > 0);
    key(&app, SDL_SCANCODE_LEFTBRACKET, SDL_KMOD_GUI);
    assert(!strcmp(sb_site_path(app.site), "directory.html"));
    assert(app.viewport.vertical.offset == offset);
    key(&app, SDL_SCANCODE_HOME, 0);
    for (int i = 0; i < 7; ++i) key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 300);
    check_entries(&app, false);
    capture(&app, dir, "directory-300");
    for (int i = 0; i < 3; ++i) key(&app, SDL_SCANCODE_TAB, 0);
    const sb_command *observation = find(app.view, SB_TEXT, "Observation");
    assert(observation && sb_view_focused_link(app.view) == observation->link);
    assert(observation->x + observation->w <= app.page.frame.w);
    int y = observation->y - app.viewport.vertical.offset;
    assert(y >= 0 && y + observation->h <= app.page.frame.h);
    capture(&app, dir, "directory-300-link");
    key(&app, SDL_SCANCODE_HOME, 0);
    key(&app, SDL_SCANCODE_0, SDL_KMOD_GUI);
    resize(&app, 800, 600);
    const sb_command *key_link = find(app.view, SB_TEXT, "Observation");
    assert(key_link);
    click(&app, key_link->x + 2, top + key_link->y + 2);
    assert(!strcmp(sb_site_path(app.site), "key.html"));
    viewer_close(&app);
    return 0;
}
