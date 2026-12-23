#include "site_window_helpers.h"

static const sb_command *marker(const sb_view *view, const char *text) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_TEXT && c->text_offset == SIZE_MAX && c->text &&
            !strcmp(c->text, text)) return c;
    }
    assert(!"missing ordered-list marker");
    return NULL;
}
static const sb_command *top_link(const sb_view *view, int scroll, int height) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_TEXT && c->link && c->w > 0 && c->h > 0 &&
            !strcmp(sb_view_link_href(view, c->link), "#top") &&
            c->y >= scroll && c->y + c->h <= scroll + height)
            return c;
    }
    assert(!"return link not visible");
    return NULL;
}
static void check_lists(const sb_view *view) {
    const sb_command *five = marker(view, "5."), *zero = marker(view, "0.");
    const sb_command *ten = marker(view, "10."), *eleven = marker(view, "11.");
    const sb_command *fifteen = marker(view, "15.");
    assert(five->y < zero->y && zero->y < ten->y && ten->y < eleven->y &&
           eleven->y < fifteen->y);
    const char *plain = sb_view_text(view);
    assert(strstr(plain, "Finish with a note on the wind.") && !strstr(plain, "15."));
}
int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    assert(!viewer_open(&app, argv[1], 2));
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(app.window);
    assert(!viewer_dispatch(&app, &focus));
    resize(&app, 800, 600);
    assert(!strcmp(sb_view_title(app.view), "The dawn count"));
    check_lists(app.view);
    uint64_t parses = app.view->parses;
    capture(&app, dir, "countdown-wide");
    resize(&app, 320, 480);
    check_lists(app.view);
    capture(&app, dir, "countdown-narrow");
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 125 && app.view->parses == parses);
    check_lists(app.view);
    capture(&app, dir, "countdown-zoom");
    key(&app, SDL_SCANCODE_END, 0);
    assert(app.viewport.vertical.offset > 0);
    const sb_command *last = marker(app.view, "15.");
    assert(last->y >= app.viewport.vertical.offset &&
           last->y < app.viewport.vertical.offset + app.page.frame.h);
    const sb_command *link = top_link(app.view, app.viewport.vertical.offset, app.page.frame.h);
    assert(sb_view_link_at(app.view, link->x + link->w / 2, link->y + 1) == link->link);
    capture(&app, dir, "countdown-bottom");
    int x = app.page.frame.x + link->x + link->w / 2;
    int y = app.page.frame.y + link->y - app.viewport.vertical.offset + 1;
    click(&app, x, y);
    int top = sb_view_fragment_y(app.view, "#top");
    assert(top >= 0 && top - app.viewport.vertical.offset >= 0 &&
           top - app.viewport.vertical.offset < app.page.frame.h);
    assert(app.view->parses == parses);
    capture(&app, dir, "countdown-top");
    viewer_close(&app);
    return 0;
}
