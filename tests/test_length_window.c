#include "site_window_helpers.h"

static void type_text(viewer *app, const char *value) {
    SDL_Event e = {0};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.windowID = SDL_GetWindowID(app->window);
    e.text.text = value;
    assert(!viewer_dispatch(app, &e));
    assert(!app->form_notice[0]);
}
static void check_notice(viewer *app, size_t target, const char *message) {
    assert(!strcmp(app->form_notice, message));
    assert(target && sb_view_focused(app->view) == target && app->editing == target);
    int x, y, w, h;
    assert(!sb_view_control_box(app->view, target, &x, &y, &w, &h));
    int offset = app->viewport.vertical.offset;
    assert(y >= offset && y + h <= offset + app->page.frame.h);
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
    capture(&app, dir, "length-start");
    key(&app, SDL_SCANCODE_TAB, 0);
    size_t tag = sb_view_focused(app.view);
    assert(tag && sb_view_field_min_length(app.view, tag) == 3);
    key(&app, SDL_SCANCODE_RETURN, 0);
    check_notice(&app, tag, "Enter a value for this field");
    type_text(&app, "OW");
    key(&app, SDL_SCANCODE_RETURN, 0);
    check_notice(&app, tag, "Use at least 3 characters");
    capture(&app, dir, "length-short");
    type_text(&app, "L-NEST");
    resize(&app, 320, 360);
    key(&app, SDL_SCANCODE_TAB, 0);
    size_t place = sb_view_focused(app.view);
    assert(place && sb_view_field_max_length(app.view, place) == 20);
    type_text(&app, "E");
    key(&app, SDL_SCANCODE_RETURN, 0);
    check_notice(&app, tag, "Use at most 6 characters");
    assert(!strcmp(sb_view_field_value(app.view, tag), "OWL-NEST"));
    capture(&app, dir, "length-long");
    key(&app, SDL_SCANCODE_A, SDL_KMOD_GUI);
    type_text(&app, "OWL");
    key(&app, SDL_SCANCODE_RETURN, 0);
    check_notice(&app, place, "Use at least 2 characters");
    capture(&app, dir, "length-place");
    type_text(&app, "ast");
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!strcmp(app.form_notice, "Offline preview  POST  18 bytes"));
    sb_form_data data;
    char body[64];
    assert(!sb_view_encode_form(app.view, sb_view_default_button(app.view, tag),
                                &data, body, sizeof body));
    assert(data.post && !strcmp(body, "tag=OWL&place=East") && app.view->parses == 1);
    capture(&app, dir, "length-preview");
    viewer_close(&app);
    return 0;
}
