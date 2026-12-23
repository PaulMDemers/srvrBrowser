#include "site_window_helpers.h"

static size_t by_id(sb_view *view, const char *id) {
    for (size_t i = 1; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing fixture control");
    return 0;
}
static void focus_window(viewer *app) {
    SDL_Event e = {0};
    e.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    e.window.windowID = SDL_GetWindowID(app->window);
    assert(!viewer_dispatch(app, &e));
}
typedef struct { unsigned submits; } submit_log;
static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    submit_log *log = context;
    if (event->type == SB_SUBMIT && event->phase == SB_AT_TARGET) {
        sb_form_data data;
        char body[128];
        assert(!sb_view_encode_form(view, event->submitter, &data, body, sizeof(body)));
        assert(data.post && !strcmp(body, "station=Ridge-07&observer=Sam") &&
               data.length == strlen(body));
        ++log->submits;
    }
    return 0;
}
static void input(viewer *app, bool composition, const char *text) {
    SDL_Event e = {0};
    if (composition) {
        e.type = SDL_EVENT_TEXT_EDITING;
        e.edit.windowID = SDL_GetWindowID(app->window);
        e.edit.text = text;
    } else {
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.windowID = SDL_GetWindowID(app->window);
        e.text.text = text;
    }
    assert(!viewer_dispatch(app, &e));
}
static void selected_field(viewer *app, size_t field, size_t anchor, size_t focus) {
    size_t a, f;
    assert(!sb_view_field_selection(app->view, field, &a, &f));
    assert(a == anchor && f == focus);
}
int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    viewer app;
    assert(!viewer_open(&app, argv[1], 2));
    resize(&app, 800, 600);
    focus_window(&app);
    size_t station = by_id(app.view, "station"), observer = by_id(app.view, "observer");
    assert(sb_view_field_readonly(app.view, station) &&
           !sb_view_field_readonly(app.view, observer));
    submit_log log = {0};
    sb_view_set_event_handler(app.view, observe, &log);
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == station && app.editing == station &&
           !SDL_TextInputActive(app.window));
    assert(!strcmp(sb_view_field_value(app.view, station), "Ridge-07"));
    key(&app, SDL_SCANCODE_A, SDL_KMOD_GUI);
    selected_field(&app, station, 0, strlen("Ridge-07"));
    key(&app, SDL_SCANCODE_X, SDL_KMOD_GUI);
    key(&app, SDL_SCANCODE_V, SDL_KMOD_GUI);
    key(&app, SDL_SCANCODE_BACKSPACE, 0);
    key(&app, SDL_SCANCODE_DELETE, 0);
    input(&app, false, "ignored");
    input(&app, true, "ignored");
    assert(!strcmp(sb_view_field_value(app.view, station), "Ridge-07") &&
           !app.preediting && !app.view->composing && !SDL_TextInputActive(app.window));
    selected_field(&app, station, 0, strlen("Ridge-07"));
    key(&app, SDL_SCANCODE_HOME, 0);
    selected_field(&app, station, 0, 0);
    key(&app, SDL_SCANCODE_RIGHT, SDL_KMOD_SHIFT);
    selected_field(&app, station, 0, 1);
    int x, y, width, height;
    assert(!sb_view_control_box(app.view, station, &x, &y, &width, &height));
    int px = app.page.frame.x + x, py = app.page.frame.y + y - app.viewport.vertical.offset;
    drag(&app, px + 4, py + height / 2, px + width - 4, py + height / 2);
    size_t a, f;
    assert(!sb_view_field_selection(app.view, station, &a, &f) && a != f);
    resize(&app, 600, 420);
    assert(sb_view_focused(app.view) == station && app.editing == station &&
           !SDL_TextInputActive(app.window));
    capture(&app, argc == 3 ? argv[2] : NULL, "readonly-field");
    key(&app, SDL_SCANCODE_F, SDL_KMOD_GUI);
    assert(app.finding && !app.editing && SDL_TextInputActive(app.window));
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    assert(!app.finding && !app.editing && !SDL_TextInputActive(app.window));
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == station && app.editing == station &&
           !SDL_TextInputActive(app.window));
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(sb_view_focused(app.view) == observer && app.editing == observer &&
           SDL_TextInputActive(app.window));
    assert(!strcmp(app.form_notice, "Enter a value for this field"));
    input(&app, false, "Sam");
    assert(!strcmp(sb_view_field_value(app.view, observer), "Sam"));
    key(&app, SDL_SCANCODE_TAB, SDL_KMOD_SHIFT);
    assert(sb_view_focused(app.view) == station && app.editing == station &&
           !SDL_TextInputActive(app.window));
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == observer && app.editing == observer &&
           SDL_TextInputActive(app.window));
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(log.submits == 1 && strstr(app.form_notice, "Offline preview  POST"));
    capture(&app, argc == 3 ? argv[2] : NULL, "readonly-preview");
    sb_view_set_event_handler(app.view, NULL, NULL);
    viewer_close(&app);
    return 0;
}
