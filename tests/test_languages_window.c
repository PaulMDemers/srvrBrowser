#include "site_window_helpers.h"

static void check_composition(viewer *app) {
    struct desk_canvas *canvas = &app->host.canvas;
    struct desk_rect area = desk_canvas_physical_rect(canvas, desk_edit_viewport(&app->find.query));
    int selected = 0, longest = 0;
    for (int y = 0; y < area.h; y++) {
        int line = 0;
        for (int x = 0; x < area.w; x++) {
            uint32_t pixel = canvas->pixels[(size_t)(area.y + y) * canvas->stride + area.x + x];
            if (pixel == desk_theme_silver.selected) ++selected;
            if (pixel == desk_theme_silver.accent) ++line;
        }
        if (line > longest) longest = line;
    }
    assert(selected > 0);
    assert(longest > 24); /* Composition underline, wider than a caret. */
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    assert(!viewer_open(&app, argv[1], 2));
    assert(app.view->layout.graphemes);
    const sb_command *greek = find(app.view, SB_TEXT, "Σελήνη");
    assert(greek && greek->w > 0);
    capture(&app, dir, "languages");
    int wide_height = sb_view_height(app.view);
    resize(&app, 320, 420);
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(app.window);
    assert(!viewer_dispatch(&app, &focus));
    assert(sb_view_height(app.view) > wide_height);
    key(&app, SDL_SCANCODE_F, SDL_KMOD_GUI);
    SDL_Event edit = {0};
    edit.type = SDL_EVENT_TEXT_EDITING;
    edit.edit.windowID = SDL_GetWindowID(app.window);
    edit.edit.text = "山の上";
    edit.edit.start = 2;
    edit.edit.length = 1;
    assert(!viewer_dispatch(&app, &edit) && app.host.composing);
    capture(&app, dir, "languages-preedit");
    assert(!app.find.text.length);
    check_composition(&app);
    SDL_Event input = {0};
    input.type = SDL_EVENT_TEXT_INPUT;
    input.text.windowID = SDL_GetWindowID(app.window);
    input.text.text = "山の上に細い雲";
    assert(!viewer_dispatch(&app, &input) && !app.no_match);
    assert(!app.host.composing);
    assert(app.viewport.vertical.offset > 0);
    size_t length;
    const char *selected = sb_view_selection(app.view, &length);
    assert(selected && length == strlen(input.text.text) && !memcmp(selected, input.text.text, length));
    capture(&app, dir, "languages-find");
    struct desk_rect field = desk_edit_viewport(&app.find.query);
    click(&app, field.x + 32, field.y + 8);
    assert(app.find.text.caret == strlen("山の"));
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    key(&app, SDL_SCANCODE_END, 0);
    capture(&app, dir, "languages-narrow");
    const sb_command *link = find(app.view, SB_TEXT, "夜");
    assert(link && link->link);
    int y = link->y - app.viewport.vertical.offset;
    assert(y >= 0 && y < app.page.frame.h);
    click(&app, link->x + 1, y + 2);
    assert(app.viewport.vertical.offset == sb_view_fragment_y(app.view, "#start"));
    viewer_close(&app);
    return 0;
}
