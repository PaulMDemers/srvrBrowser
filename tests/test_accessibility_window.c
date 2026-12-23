#include "site_window_helpers.h"
#include <srvr_browser/accessibility.h>

static void window_focus(viewer *app) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    event.window.windowID = SDL_GetWindowID(app->window);
    assert(!viewer_dispatch(app, &event));
}
static sb_ax_node named(sb_view *view, sb_ax_role role, const char *name) {
    sb_ax_node node;
    for (size_t i = 0; i < sb_view_ax_count(view); ++i) {
        assert(!sb_view_ax_at(view, i, &node));
        if (node.role == role && !strcmp(node.name, name)) return node;
    }
    fprintf(stderr, "missing accessible role %d name '%s'\n", role, name);
    assert(0); return (sb_ax_node){0};
}
static unsigned cancel_submit(void *context, const sb_view *view, const sb_event *event) {
    unsigned *count = context;
    (void)view;
    if (event->type == SB_SUBMIT && event->phase == SB_AT_TARGET) {
        ++*count;
        return SB_PREVENT_DEFAULT;
    }
    return 0;
}
int main(int argc, char **argv) {
    viewer app;
    sb_ax_node field, choice, check, button, current;
    unsigned cancelled = 0;
    const char *dir;
    assert(argc == 2 || argc == 3);
    dir = argc == 3 ? argv[2] : NULL;
    assert(!viewer_open(&app, argv[1], 2));
    resize(&app, 800, 600);
    window_focus(&app);
    assert(!sb_view_ax_prepare(app.view) && sb_view_ax_count(app.view) > 4);
    assert(!sb_view_ax_at(app.view, 0, &current) && current.role == SB_AX_DOCUMENT);
    field = named(app.view, SB_AX_FIELD, "Viewing spot");
    choice = named(app.view, SB_AX_SELECT, "Cloud cover");
    check = named(app.view, SB_AX_CHECKBOX, "Moon visible");
    button = named(app.view, SB_AX_BUTTON, "Preview report");
    assert(field.enabled && field.w > 0 && field.h > 0 && (field.actions & SB_AX_EDIT));
    assert(!strcmp(field.value, "Cedar Point") && !strcmp(choice.value, "Scattered clouds"));
    assert(!check.checked && (button.actions & SB_AX_PRESS));

    assert(!viewer_ax_action(&app, field.handle, SB_AX_FOCUS, NULL, 0));
    assert(!sb_view_ax_get(app.view, field.handle, &current) && current.focused);
    assert(app.editing == field.handle.node && SDL_TextInputActive(app.window));
    SDL_Event composition = {0};
    composition.type = SDL_EVENT_TEXT_EDITING;
    composition.edit.windowID = SDL_GetWindowID(app.window);
    composition.edit.text = "\xe5\xb1\xb1";
    assert(!viewer_dispatch(&app, &composition) && app.preediting && app.view->composing);
    assert(!viewer_ax_action(&app, field.handle, SB_AX_EDIT, "Lake \xe6\x9d\xb1\xe4\xba\xac", 0));
    assert(!app.preediting && !app.view->composing);
    assert(!sb_view_ax_get(app.view, field.handle, &current) &&
           !strcmp(current.value, "Lake \xe6\x9d\xb1\xe4\xba\xac"));

    assert(!viewer_ax_action(&app, choice.handle, SB_AX_PRESS, NULL, 0));
    assert(app.picker.opened && app.picker_target == choice.handle.node && !SDL_TextInputActive(app.window));
    assert(!viewer_ax_action(&app, choice.handle, SB_AX_CHOOSE, NULL, 2));
    assert(!app.picker.opened && !sb_view_ax_get(app.view, choice.handle, &current) &&
           !strcmp(current.value, "Overcast"));
    assert(!viewer_ax_action(&app, check.handle, SB_AX_PRESS, NULL, 0));
    assert(!sb_view_ax_get(app.view, check.handle, &current) && current.checked);
    capture(&app, dir, "ax-report");
    assert(!viewer_ax_action(&app, button.handle, SB_AX_PRESS, NULL, 0));
    assert(!strcmp(app.form_notice, "Offline preview  POST  67 bytes"));
    capture(&app, dir, "ax-preview");
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    sb_view_set_event_handler(app.view, cancel_submit, &cancelled);
    assert(!viewer_ax_action(&app, button.handle, SB_AX_PRESS, NULL, 0));
    assert(cancelled == 1 && !app.form_notice[0]);
    sb_view_set_event_handler(app.view, NULL, NULL);

    resize(&app, 320, 240);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 110 && !sb_view_ax_prepare(app.view));
    assert(!sb_view_ax_get(app.view, button.handle, &current));
    assert(!viewer_ax_action(&app, button.handle, SB_AX_FOCUS, NULL, 0));
    assert(app.viewport.vertical.offset > 0 && !sb_view_ax_get(app.view, button.handle, &current));
    assert(current.y - app.viewport.vertical.offset < app.page.frame.h &&
           current.y + current.h - app.viewport.vertical.offset > 0);
    capture(&app, dir, "ax-narrow");
    {
        const char *next = "<p>Replacement</p>";
        assert(!sb_view_load_html(app.view, next, strlen(next)) && !sb_view_ax_prepare(app.view));
        assert(sb_view_ax_get(app.view, field.handle, &current) == -1);
        assert(viewer_ax_action(&app, field.handle, SB_AX_FOCUS, NULL, 0) == -1);
    }
    viewer_close(&app);
    puts("accessibility window actions passed");
    return 0;
}
