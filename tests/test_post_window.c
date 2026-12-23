#include "site_window_helpers.h"
#include <errno.h>
#include <stdlib.h>

typedef struct {
    unsigned submits;
    bool cancel;
} history;
static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    history *h = context;
    (void)view;
    if (event->type == SB_SUBMIT && event->phase == SB_AT_TARGET) {
        assert(event->cancelable && event->submitter);
        ++h->submits;
        if (h->cancel)
            return SB_PREVENT_DEFAULT;
    }
    return 0;
}
static void pump_once(viewer *app) {
    SDL_Event e;
    while (SDL_PollEvent(&e))
        assert(!viewer_dispatch(app, &e));
    assert(!viewer_pump(app));
}
static void wait_idle(viewer *app) {
    Uint64 until = SDL_GetTicks() + 10000;
    do {
        pump_once(app);
        if (!app->loading)
            return;
        SDL_Delay(2);
    } while (SDL_GetTicks() < until);
    assert(!"timed out waiting for HTTPS");
}
static void pump_for(viewer *app, Uint64 ms) {
    Uint64 until = SDL_GetTicks() + ms;
    do {
        pump_once(app);
        SDL_Delay(2);
    } while (SDL_GetTicks() < until);
}
static void focus(viewer *app) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    event.window.windowID = SDL_GetWindowID(app->window);
    assert(!viewer_dispatch(app, &event));
}
static size_t id_node(const sb_view *v, const char *id) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    return 0;
}
static void open_fixture(viewer *app, const char *path) {
    assert(sb_site_open(app->site, path, app->viewport.vertical.offset) == 1);
    app->loading = true;
    wait_idle(app);
    assert(!app->retry && !strcmp(sb_site_path(app->site), path + 1));
    focus(app);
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
static size_t edit_report(viewer *app) {
    size_t field = id_node(app->view, "where"), select = id_node(app->view, "cover");
    size_t check = id_node(app->view, "moon"), button = id_node(app->view, "send");
    assert(field && select && check && button);
    assert(!sb_view_focus(app->view, 0));
    key(app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app->view) == field && app->editing == field);
    key(app, SDL_SCANCODE_A, SDL_KMOD_GUI);
    SDL_Event text = {0};
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.windowID = SDL_GetWindowID(app->window);
    text.text.text = "Lake \xe6\x9d\xb1\xe4\xba\xac";
    assert(!viewer_dispatch(app, &text));
    key(app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app->view) == select);
    key(app, SDL_SCANCODE_DOWN, 0);
    assert(sb_view_selected_index(app->view, select) == 2);
    key(app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app->view) == check);
    space(app);
    assert(sb_view_checked(app->view, check) == 1);
    key(app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app->view) == button);
    return field;
}
static void click_control(viewer *app, size_t target) {
    int x, y, w, h;
    assert(!sb_view_control_box(app->view, target, &x, &y, &w, &h));
    int cy = app->page.frame.y + y - app->viewport.vertical.offset + h / 2;
    assert(cy >= app->page.frame.y && cy < app->page.frame.y + app->page.frame.h);
    click(app, app->page.frame.x + x + w / 2, cy);
}
static void toolbar_reload(viewer *app) {
    struct desk_rect r = app->navigation[2].frame;
    assert(app->navigation[2].enabled && r.w > 0 && r.h > 0);
    click(app, r.x + r.w / 2, r.y + r.h / 2);
}
static size_t edit_report_pointer(viewer *app) {
    size_t field = id_node(app->view, "where"), select = id_node(app->view, "cover");
    size_t check = id_node(app->view, "moon");
    assert(field && select && check);
    desk_scrollbar_set(&app->viewport.vertical, 0);
    click_control(app, field);
    assert(app->editing == field);
    key(app, SDL_SCANCODE_A, SDL_KMOD_GUI);
    SDL_Event text = {0};
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.windowID = SDL_GetWindowID(app->window);
    text.text.text = "Lake \xe6\x9d\xb1\xe4\xba\xac";
    assert(!viewer_dispatch(app, &text));
    click_control(app, select);
    assert(app->picker.opened);
    struct desk_rect row = desk_popup_row(&app->picker, 2);
    assert(row.w > 0 && row.h > 0);
    click(app, row.x + row.w / 2, row.y + row.h / 2);
    assert(!app->picker.opened && sb_view_selected_index(app->view, select) == 2);
    click_control(app, check);
    assert(sb_view_checked(app->view, check) == 1);
    return field;
}
static void assert_reset(viewer *app) {
    size_t field = id_node(app->view, "where"), select = id_node(app->view, "cover");
    size_t check = id_node(app->view, "moon");
    assert(field && select && check &&
           !strcmp(sb_view_field_value(app->view, field), "Cedar Point"));
    assert(sb_view_selected_index(app->view, select) == 1 && !sb_view_checked(app->view, check));
}
static void assert_edited(viewer *app, size_t field, const char *path) {
    size_t select = id_node(app->view, "cover"), check = id_node(app->view, "moon");
    assert(!strcmp(sb_site_path(app->site), path) &&
           !strcmp(sb_view_field_value(app->view, field), "Lake \xe6\x9d\xb1\xe4\xba\xac"));
    assert(sb_view_selected_index(app->view, select) == 2 &&
           sb_view_checked(app->view, check) == 1);
}
int main(int argc, char **argv) {
    assert(argc == 3 || argc == 4);
    char *end;
    errno = 0;
    unsigned long port = strtoul(argv[1], &end, 10);
    assert(!errno && end != argv[1] && !*end && port > 0 && port <= 65535);
    const char *dir = argc == 4 ? argv[3] : NULL;
    viewer app;
    history log = {0};
    assert(!viewer_open_loopback(&app, (unsigned)port, argv[2], "/form", 2));
    wait_idle(&app);
    resize(&app, 800, 600);
    focus(&app);
    assert(!strcmp(sb_view_title(app.view), "Field report"));
    sb_view_set_event_handler(app.view, observe, &log);
    capture(&app, dir, "post-form");
    /* Default submit, followed by a GET back to the form. */
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_field_value(app.view, sb_view_focused(app.view)));
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(app.loading && log.submits == 1);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(log.submits == 1);
    wait_idle(&app);
    assert(!strcmp(sb_view_title(app.view), "Report received") &&
           !strcmp(sb_site_path(app.site), "receipt"));
    key(&app, SDL_SCANCODE_LEFT, SDL_KMOD_ALT);
    wait_idle(&app);
    assert(!strcmp(sb_site_path(app.site), "form"));
    focus(&app);

    size_t field = edit_report(&app);
    log.cancel = true;
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!app.loading && log.submits == 2);
    assert_edited(&app, field, "form");
    log.cancel = false;
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(app.loading && log.submits == 3);
    key(&app, SDL_SCANCODE_RETURN, 0);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(log.submits == 3);
    capture(&app, dir, "post-loading");
    wait_idle(&app);
    assert(!strcmp(sb_view_title(app.view), "Report received") &&
           !strcmp(sb_site_path(app.site), "receipt"));
    capture(&app, dir, "post-receipt");
    key(&app, SDL_SCANCODE_R, SDL_KMOD_GUI);
    wait_idle(&app);
    assert(!strcmp(sb_site_path(app.site), "receipt"));
    key(&app, SDL_SCANCODE_LEFT, SDL_KMOD_ALT);
    wait_idle(&app);
    assert(!strcmp(sb_site_path(app.site), "form"));
    key(&app, SDL_SCANCODE_RIGHT, SDL_KMOD_ALT);
    wait_idle(&app);
    assert(!strcmp(sb_site_path(app.site), "receipt") && log.submits == 3);

    open_fixture(&app, "/form-reject");
    field = edit_report_pointer(&app);
    click_control(&app, id_node(app.view, "send"));
    assert(app.loading);
    wait_idle(&app);
    assert(!app.retry && *sb_site_message(app.site));
    assert_edited(&app, field, "form-reject");
    capture(&app, dir, "post-error");
    resize(&app, 320, 260);
    capture(&app, dir, "post-error-narrow");
    resize(&app, 800, 600);
    focus(&app);
    toolbar_reload(&app);
    wait_idle(&app);
    assert(!app.retry && !strcmp(sb_site_path(app.site), "form-reject"));
    assert_reset(&app);
    assert(!sb_view_focus(app.view, 0));
    for (int i = 0; i < 5; ++i)
        key(&app, SDL_SCANCODE_TAB, 0);
    size_t retry_link = sb_view_focused_link(app.view);
    assert(retry_link && !strcmp(sb_view_link_href(app.view, retry_link), "/retry"));
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(app.loading);
    wait_idle(&app);
    assert(app.retry && !strcmp(sb_site_path(app.site), "form-reject"));
    assert(!strcmp(app.last_href, "/retry"));
    toolbar_reload(&app);
    wait_idle(&app);
    assert(!app.retry && !strcmp(sb_site_path(app.site), "retry") &&
           !strcmp(sb_view_title(app.view), "Recovered"));
    key(&app, SDL_SCANCODE_LEFT, SDL_KMOD_ALT);
    wait_idle(&app);
    assert(!strcmp(sb_site_path(app.site), "form-reject"));
    key(&app, SDL_SCANCODE_RIGHT, SDL_KMOD_ALT);
    wait_idle(&app);
    assert(!strcmp(sb_site_path(app.site), "retry"));

    open_fixture(&app, "/form-slow");
    field = edit_report(&app);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(app.loading);
    pump_for(&app, 150);
    assert(app.loading);
    toolbar_reload(&app); /* The third toolbar button is Stop while loading. */
    pump_once(&app);
    assert(!app.loading && !app.retry);
    assert_edited(&app, field, "form-slow");
    capture(&app, dir, "post-stopped");
    toolbar_reload(&app);
    wait_idle(&app);
    assert(!app.retry && !strcmp(sb_site_path(app.site), "form-slow"));
    assert_reset(&app);

    open_fixture(&app, "/form-empty");
    assert(!sb_view_focus(app.view, 0));
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == id_node(app.view, "send"));
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(app.loading);
    wait_idle(&app);
    assert(!strcmp(sb_site_path(app.site), "receipt") &&
           !strcmp(sb_view_title(app.view), "Report received"));
    capture(&app, dir, "post-empty");

    /* A missing required value never reaches HTTPS; after correction the
     * server checks the exact body and observes exactly one POST. */
    open_fixture(&app, "/form-required");
    field = id_node(app.view, "where");
    assert(field && sb_view_required(app.view, field) && sb_view_value_missing(app.view, field));
    assert(!sb_view_focus(app.view, 0));
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == field && app.editing == field);
    unsigned submits = log.submits;
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!app.loading && log.submits == submits && sb_view_focused(app.view) == field);
    assert(!strcmp(app.form_notice, "Enter a value for this field"));
    capture(&app, dir, "post-required");
    pump_for(&app, 150);
    assert(!app.loading && !strcmp(sb_site_path(app.site), "form-required"));
    SDL_Event corrected = {0};
    corrected.type = SDL_EVENT_TEXT_INPUT;
    corrected.text.windowID = SDL_GetWindowID(app.window);
    corrected.text.text = "Cedar Point";
    assert(!viewer_dispatch(&app, &corrected));
    assert(!sb_view_value_missing(app.view, field) && !app.form_notice[0]);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(app.loading && log.submits == submits + 1);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(log.submits == submits + 1);
    wait_idle(&app);
    assert(!strcmp(sb_site_path(app.site), "receipt") &&
           !strcmp(sb_view_title(app.view), "Report received"));
    viewer_close(&app);
    puts("HTTPS POST window checks passed");
    return 0;
}
