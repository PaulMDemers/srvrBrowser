#include "site_window_helpers.h"
#include <srvr_browser/accessibility.h>

typedef struct { size_t form; unsigned submits; } logbook;
static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    (void)view;
    logbook *log = context;
    if (event->type == SB_SUBMIT && event->phase == SB_AT_TARGET) {
        assert(event->target == log->form);
        ++log->submits;
    }
    return 0;
}
static size_t id_node(const sb_view *v, const char *id) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing fixture id");
    return 0;
}
static void focus_window(viewer *app) {
    SDL_Event e = {0};
    e.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    e.window.windowID = SDL_GetWindowID(app->window);
    assert(!viewer_dispatch(app, &e));
}
static void visible(const viewer *app, size_t node) {
    int x, y, w, h;
    assert(!sb_view_control_box(app->view, node, &x, &y, &w, &h));
    assert(y >= app->viewport.vertical.offset &&
           y + h <= app->viewport.vertical.offset + app->viewport.clip.h);
}
static void click_control(viewer *app, size_t node) {
    int x, y, w, h;
    assert(!sb_view_control_box(app->view, node, &x, &y, &w, &h));
    visible(app, node);
    click(app, app->page.frame.x + x + w / 2,
          app->page.frame.y + y - app->viewport.vertical.offset + h / 2);
}
static sb_ax_handle ax_button(viewer *app, size_t target) {
    assert(!sb_view_ax_prepare(app->view));
    for (size_t i = 0; i < sb_view_ax_count(app->view); ++i) {
        sb_ax_node item;
        assert(!sb_view_ax_at(app->view, i, &item));
        if (item.handle.node == target) return item.handle;
    }
    assert(!"submit button absent from accessibility tree");
    return (sb_ax_handle){0};
}
static void space(viewer *app) {
    SDL_Event e = {0};
    e.key.windowID = SDL_GetWindowID(app->window);
    e.key.scancode = SDL_SCANCODE_SPACE;
    e.type = SDL_EVENT_KEY_DOWN;
    assert(!viewer_dispatch(app, &e));
    e.type = SDL_EVENT_KEY_UP;
    assert(!viewer_dispatch(app, &e));
}
static void tall_and_hidden(viewer *app, logbook *log, const char *dir) {
    const char *tall =
        "<form id=long><label for=early>First field</label>"
        "<input id=early name=early required>"
        "<p>One line of separation</p><p>One line of separation</p>"
        "<p>One line of separation</p><p>One line of separation</p>"
        "<p>One line of separation</p><p>One line of separation</p>"
        "<p>One line of separation</p><p>One line of separation</p>"
        "<p>One line of separation</p><p>One line of separation</p>"
        "<p>One line of separation</p><p>One line of separation</p>"
        "<p>One line of separation</p><p>One line of separation</p>"
        "<p>One line of separation</p><p>One line of separation</p>"
        "<p>One line of separation</p><p>One line of separation</p>"
        "<button id=bottom>Send</button></form>";
    key(app, SDL_SCANCODE_ESCAPE, 0);
    assert(!sb_view_load_html(app->view, tall, strlen(tall)));
    assert(!viewer_refresh_page(app));
    assert(!viewer_field_sync(app));
    app->dirty = true;
    log->form = id_node(app->view, "long");
    size_t early = id_node(app->view, "early"), bottom = id_node(app->view, "bottom");
    unsigned submitted = log->submits;
    key(app, SDL_SCANCODE_END, 0);
    int bottom_scroll = app->viewport.vertical.offset;
    int y = sb_view_focus_y(app->view, early);
    assert(bottom_scroll > 0 && y >= 0 && y < bottom_scroll);
    click_control(app, bottom);
    assert(log->submits == submitted && sb_view_focused(app->view) == early &&
           app->editing == early && SDL_TextInputActive(app->window));
    assert(!strcmp(app->form_notice, "Enter a value for this field"));
    assert(app->viewport.vertical.offset < bottom_scroll);
    visible(app, early);
    capture(app, dir, "validation-tall");

    const char *hidden = "<form id=hidden-form><input id=hidden name=hidden required "
                         "style='display:none'><button id=hidden-send>Send</button></form>";
    key(app, SDL_SCANCODE_ESCAPE, 0);
    assert(!sb_view_load_html(app->view, hidden, strlen(hidden)));
    assert(!viewer_refresh_page(app));
    assert(!viewer_field_sync(app));
    app->dirty = true;
    log->form = id_node(app->view, "hidden-form");
    size_t hidden_send = id_node(app->view, "hidden-send");
    assert(!sb_view_focus(app->view, hidden_send));
    key(app, SDL_SCANCODE_RETURN, 0);
    assert(log->submits == submitted && !sb_view_focused(app->view) && !app->editing &&
           !SDL_TextInputActive(app->window));
    assert(!strcmp(app->form_notice, "Invalid control unavailable"));
    capture(app, dir, "validation-hidden");
}
int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    assert(!viewer_open(&app, argv[1], 2));
    resize(&app, 800, 600);
    focus_window(&app);
    size_t form = id_node(app.view, "report"), place = id_node(app.view, "place"),
           sky = id_node(app.view, "sky"), confirm = id_node(app.view, "confirm"),
           send = id_node(app.view, "send");
    logbook log = {.form = form};
    sb_view_set_event_handler(app.view, observe, &log);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 110);
    resize(&app, 320, 480);
    key(&app, SDL_SCANCODE_END, 0);
    click_control(&app, send);
    assert(!log.submits && sb_view_focused(app.view) == place && app.editing == place &&
           SDL_TextInputActive(app.window));
    assert(!strcmp(app.form_notice, "Enter a value for this field"));
    visible(&app, place);
    capture(&app, dir, "validation-field");
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!log.submits && sb_view_focused(app.view) == place && app.editing == place &&
           !strcmp(app.form_notice, "Enter a value for this field"));
    SDL_Event input = {0};
    input.type = SDL_EVENT_TEXT_INPUT;
    input.text.windowID = SDL_GetWindowID(app.window);
    input.text.text = "Cedar Point";
    assert(!viewer_dispatch(&app, &input));
    assert(!strcmp(sb_view_field_value(app.view, place), "Cedar Point"));
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!log.submits && sb_view_focused(app.view) == sky && !app.editing &&
           !strcmp(app.form_notice, "Choose an option"));
    visible(&app, sky);
    capture(&app, dir, "validation-select");
    key(&app, SDL_SCANCODE_SPACE, 0);
    assert(app.picker.opened && app.picker_target == sky);
    key(&app, SDL_SCANCODE_DOWN, 0);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!app.picker.opened && sb_view_selected_index(app.view, sky) == 1);
    sb_ax_handle button = ax_button(&app, send);
    assert(!viewer_ax_action(&app, button, SB_AX_PRESS, NULL, 0));
    assert(!log.submits && sb_view_focused(app.view) == confirm &&
           !strcmp(app.form_notice, "Check this box to continue"));
    visible(&app, confirm);
    capture(&app, dir, "validation-checkbox");
    space(&app);
    assert(sb_view_checked(app.view, confirm) == 1);
    button = ax_button(&app, send);
    assert(!viewer_ax_action(&app, button, SB_AX_PRESS, NULL, 0));
    assert(log.submits == 1 && strstr(app.form_notice, "Offline preview  POST"));
    capture(&app, dir, "validation-preview");
    tall_and_hidden(&app, &log, dir);
    sb_view_set_event_handler(app.view, NULL, NULL);
    viewer_close(&app);
    return 0;
}
