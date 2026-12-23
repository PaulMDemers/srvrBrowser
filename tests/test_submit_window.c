#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "site_window_helpers.h"
#if defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#endif

typedef struct {
    size_t form, button;
    unsigned submits;
    bool cancel;
    const char *expected;
} history;
static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    history *h = context;
    if (event->type == SB_SUBMIT && event->phase == SB_AT_TARGET) {
        assert(event->target == h->form && event->submitter == h->button && event->cancelable);
        sb_form_data data;
        char encoded[512];
        assert(!sb_view_encode_form(view, event->submitter, &data, encoded, sizeof(encoded)));
        assert(data.post && !strcmp(data.action, "/observations") &&
               data.length == strlen(encoded) && !strcmp(encoded, h->expected));
        ++h->submits;
        if (h->cancel)
            return SB_PREVENT_DEFAULT;
    }
    return 0;
}
static size_t id_node(const sb_view *view, const char *id) {
    for (size_t i = 1; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id))
            return i;
    return 0;
}
static void focus(viewer *app, bool active) {
    SDL_Event event = {0};
    event.type = active ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
    event.window.windowID = SDL_GetWindowID(app->window);
    assert(!viewer_dispatch(app, &event));
}
static void key_event(viewer *app, SDL_Scancode code, bool down, bool repeat) {
    SDL_Event event = {0};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.windowID = SDL_GetWindowID(app->window);
    event.key.scancode = code;
    event.key.repeat = repeat;
    assert(!viewer_dispatch(app, &event));
}
static void space(viewer *app) {
    key_event(app, SDL_SCANCODE_SPACE, true, false);
    key_event(app, SDL_SCANCODE_SPACE, false, false);
}
static void control_point(viewer *app, size_t target, int *x, int *y) {
    int bx, by, w, h;
    assert(!sb_view_control_box(app->view, target, &bx, &by, &w, &h));
    *x = app->page.frame.x + bx + w / 2;
    *y = app->page.frame.y + by - app->viewport.vertical.offset + h / 2;
    assert(*x >= app->page.frame.x && *x < app->page.frame.x + app->page.frame.w &&
           *y >= app->page.frame.y && *y < app->page.frame.y + app->page.frame.h);
}
#if (defined(__unix__) || defined(__APPLE__)) && defined(O_NOFOLLOW) && defined(O_DIRECTORY) &&    \
    defined(O_CLOEXEC) && defined(AT_FDCWD)
static void local_site_offline(const char *path) {
    char root[4097];
    const char *slash = strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;
    size_t root_length = slash ? (size_t)(slash - path) : 1;
    assert(*name && root_length < sizeof(root));
    if (!slash)
        root[0] = '.';
    else if (!root_length) {
        root[0] = '/';
        root_length = 1;
    } else
        memcpy(root, path, root_length);
    root[root_length] = 0;
    viewer app;
    assert(!viewer_open_site(&app, root, name, 2));
    resize(&app, 800, 600);
    focus(&app, true);
    assert(app.site && !strcmp(sb_site_path(app.site), name));
    assert(!sb_site_can_move(app.site, -1) && !sb_site_can_move(app.site, 1));
    unsigned parses = app.view->parses;
    key(&app, SDL_SCANCODE_TAB, 0);
    size_t field = sb_view_focused(app.view);
    assert(field && sb_view_field_value(app.view, field));
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(app.form_notice[0] && sb_view_focused(app.view) == field &&
           !strcmp(sb_site_path(app.site), name) && app.view->parses == parses &&
           !sb_site_can_move(app.site, -1) && !sb_site_can_move(app.site, 1));
    viewer_close(&app);
}
#endif
int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    assert(!viewer_open(&app, argv[1], 2));
    resize(&app, 800, 600);
    focus(&app, true);
    size_t form = id_node(app.view, "observation"), field = id_node(app.view, "where"),
           select = id_node(app.view, "cover"), check = id_node(app.view, "moon"),
           button = id_node(app.view, "send");
    assert(form && field && select && check && button);
    history log = {.form = form,
                   .button = button,
                   .expected = "site=Lake+%E6%9D%B1%E4%BA%AC&cover=scattered&intent=preview"};
    sb_view_set_event_handler(app.view, observe, &log);
    capture(&app, dir, "report-wide");
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == field && app.editing == field &&
           SDL_TextInputActive(app.window));
    key(&app, SDL_SCANCODE_A, SDL_KMOD_GUI);
    SDL_Event text = {0};
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.windowID = SDL_GetWindowID(app.window);
    text.text.text = "Lake \xe6\x9d\xb1\xe4\xba\xac";
    assert(!viewer_dispatch(&app, &text));
    assert(!strcmp(sb_view_field_value(app.view, field), text.text.text));
    SDL_Event composition = {0};
    composition.type = SDL_EVENT_TEXT_EDITING;
    composition.edit.windowID = SDL_GetWindowID(app.window);
    composition.edit.text = "\xe5\xb1\xb1";
    assert(!viewer_dispatch(&app, &composition) && app.preediting && app.view->composing);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!log.submits && app.preediting && !app.form_notice[0]);
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    assert(!app.preediting && !app.view->composing &&
           !strcmp(sb_view_field_value(app.view, field), text.text.text));
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(log.submits == 1 && sb_view_focused(app.view) == field && app.editing == field &&
           app.form_notice[0]);
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    assert(!app.form_notice[0]);
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == select);
    key(&app, SDL_SCANCODE_DOWN, 0);
    assert(sb_view_selected_index(app.view, select) == 2);
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == check && sb_view_checked(app.view, check) == 0);
    space(&app);
    assert(sb_view_checked(app.view, check) == 1);
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == button);
    log.expected = "site=Lake+%E6%9D%B1%E4%BA%AC&cover=overcast&moon=yes&intent=preview";
    key_event(&app, SDL_SCANCODE_SPACE, true, false);
    assert(log.submits == 1 && app.view->pressed_button == button);
    capture(&app, dir, "report-pressed");
    key_event(&app, SDL_SCANCODE_SPACE, true, true);
    assert(log.submits == 1);
    key_event(&app, SDL_SCANCODE_SPACE, false, false);
    assert(log.submits == 2 && !strcmp(app.form_notice, "Offline preview  POST  67 bytes"));
    capture(&app, dir, "report-preview");
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    assert(!app.form_notice[0]);
    key_event(&app, SDL_SCANCODE_RETURN, true, false);
    assert(log.submits == 3 && app.form_notice[0]);
    key_event(&app, SDL_SCANCODE_RETURN, true, true);
    key_event(&app, SDL_SCANCODE_RETURN, false, false);
    assert(log.submits == 3);
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    assert(!app.form_notice[0]);

    key_event(&app, SDL_SCANCODE_SPACE, true, false);
    focus(&app, false);
    key_event(&app, SDL_SCANCODE_SPACE, false, false);
    focus(&app, true);
    assert(log.submits == 3 && !app.form_notice[0]);
    int x, y;
    control_point(&app, button, &x, &y);
    SDL_Event pointer = {0};
    pointer.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    pointer.button.windowID = SDL_GetWindowID(app.window);
    pointer.button.button = SDL_BUTTON_LEFT;
    pointer.button.x = x * app.host.coordinate_scale;
    pointer.button.y = y * app.host.coordinate_scale;
    assert(!viewer_dispatch(&app, &pointer));
    focus(&app, false);
    pointer.type = SDL_EVENT_MOUSE_BUTTON_UP;
    assert(!viewer_dispatch(&app, &pointer));
    focus(&app, true);
    assert(log.submits == 3 && !app.form_notice[0]);
    control_point(&app, button, &x, &y);
    drag(&app, x, y, app.page.frame.x, app.page.frame.y);
    assert(log.submits == 3 && !app.form_notice[0]);
    control_point(&app, button, &x, &y);
    click(&app, x, y);
    assert(log.submits == 4 && app.form_notice[0]);
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    assert(!app.form_notice[0]);
    log.cancel = true;
    control_point(&app, button, &x, &y);
    click(&app, x, y);
    assert(log.submits == 5 && !app.form_notice[0]);
    log.cancel = false;

    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 110);
    resize(&app, 320, 260);
    assert(!sb_view_focus(app.view, 0));
    for (int i = 0; i < 4; ++i)
        key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == button && app.viewport.vertical.offset > 0);
    capture(&app, dir, "report-narrow");
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(log.submits == 6 && app.form_notice[0]);
    capture(&app, dir, "report-narrow-preview");
    key(&app, SDL_SCANCODE_END, 0);
    assert(log.submits == 6 && app.form_notice[0]);
    control_point(&app, button, &x, &y);
    click(&app, x, y);
    assert(log.submits == 7 && app.form_notice[0]);
    assert(!strcmp(sb_view_field_value(app.view, field), "Lake \xe6\x9d\xb1\xe4\xba\xac"));
    assert(sb_view_selected_index(app.view, select) == 2 && sb_view_checked(app.view, check) == 1);
    sb_view_set_event_handler(app.view, NULL, NULL);
    const char *unsupported =
        "<form enctype='multipart/form-data'><button id=unsupported>Submit</button></form>";
    assert(!sb_view_load_html(app.view, unsupported, strlen(unsupported)));
    size_t unsupported_button = id_node(app.view, "unsupported");
    assert(unsupported_button && !sb_view_focus(app.view, unsupported_button));
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(strstr(app.form_notice, "Unsupported form"));
    viewer_close(&app);
#if (defined(__unix__) || defined(__APPLE__)) && defined(O_NOFOLLOW) && defined(O_DIRECTORY) &&    \
    defined(O_CLOEXEC) && defined(AT_FDCWD)
    local_site_offline(argv[1]);
#endif
    return 0;
}
