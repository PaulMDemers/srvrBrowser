#include "site_window_helpers.h"

static const sb_command *image_at(sb_view *v, int index) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_IMAGE && !index--) return &v->layout.commands[i];
    assert(0);
    return NULL;
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    assert(!viewer_open_site(&app, argv[1], "framing.html", 2));
    assert(!*sb_site_message(app.site));
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(app.window);
    assert(!viewer_dispatch(&app, &focus));
    const sb_command *first = image_at(app.view, 0);
    assert(first->w == 540 && first->h == 220);
    capture(&app, dir, "framing-wide");
    resize(&app, 320, 420);
    first = image_at(app.view, 0);
    assert(first->w == 284 && first->h == 116);
    capture(&app, dir, "framing-narrow");
    click(&app, first->x + 10, app.page.frame.y + first->y + 10);
    assert(app.viewport.vertical.offset == image_at(app.view, 2)->y);
    capture(&app, dir, "framing-crop");
    key(&app, SDL_SCANCODE_END, 0);
    const sb_command *strip = image_at(app.view, 3);
    int y = app.page.frame.y + strip->y - app.viewport.vertical.offset;
    assert(y >= app.page.frame.y && y + 60 < app.page.frame.y + app.page.frame.h);
    int offset = app.viewport.vertical.offset;
    click(&app, strip->x + 10, y + 57);
    assert(app.viewport.vertical.offset == offset);
    capture(&app, dir, "framing-strip");
    click(&app, strip->x + 10, y + 54);
    assert(app.viewport.vertical.offset == sb_view_fragment_y(app.view, "#start"));
    key(&app, SDL_SCANCODE_HOME, 0);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 125);
    assert(image_at(app.view, 1)->h == 200 && image_at(app.view, 2)->h == 200);
    capture(&app, dir, "framing-zoom");
    key(&app, SDL_SCANCODE_0, SDL_KMOD_GUI);
    resize(&app, 800, 600);
    assert(image_at(app.view, 0)->h == 220 && app.view->parses == 1);
    key(&app, SDL_SCANCODE_END, 0);
    capture(&app, dir, "framing-wide-end");
    const sb_command *journal = find(app.view, SB_TEXT, "journal");
    assert(journal && journal->link);
    int saved = app.viewport.vertical.offset;
    click(&app, journal->x + 2, app.page.frame.y + journal->y - saved + 2);
    assert(!strcmp(sb_site_path(app.site), "index.html"));
    key(&app, SDL_SCANCODE_END, 0);
    capture(&app, dir, "framing-journal");
    const sb_command *study = find(app.view, SB_TEXT, "Framing");
    assert(study && study->link && !strcmp(sb_view_link_href(app.view, study->link), "framing.html"));
    key(&app, SDL_SCANCODE_LEFTBRACKET, SDL_KMOD_GUI);
    assert(!strcmp(sb_site_path(app.site), "framing.html") && app.viewport.vertical.offset == saved);
    viewer_close(&app);
    return 0;
}
