#include "site_window_helpers.h"

static const sb_command *checkbox(const viewer *app, size_t node) {
    for (size_t i = 0; i < app->view->layout.count; ++i) {
        const sb_command *c = &app->view->layout.commands[i];
        if (c->op == SB_CHECKBOX && c->node == node)
            return c;
    }
    return NULL;
}
static void key_event(viewer *app, SDL_Scancode code, SDL_Keymod mod, bool down, bool repeat) {
    SDL_Event event = {0};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.windowID = SDL_GetWindowID(app->window);
    event.key.scancode = code;
    event.key.mod = mod;
    event.key.repeat = repeat;
    assert(!viewer_dispatch(app, &event));
}
static void stroke(viewer *app, SDL_Scancode code, SDL_Keymod mod) {
    key_event(app, code, mod, true, false);
    key_event(app, code, mod, false, false);
}
static void point(const viewer *app, const sb_command *command, int *x, int *y) {
    assert(command && command->w > 0 && command->h > 0);
    *x = app->page.frame.x + command->x + command->w / 2;
    *y = app->page.frame.y + command->y - app->viewport.vertical.offset + command->h / 2;
    assert(*x >= app->page.frame.x && *x < app->page.frame.x + app->page.frame.w);
    assert(*y >= app->page.frame.y && *y < app->page.frame.y + app->page.frame.h);
}
int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    assert(!viewer_open(&app, argv[1], 2));
    resize(&app, 800, 600);
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(app.window);
    assert(!viewer_dispatch(&app, &focus));
    assert(!strcmp(SDL_GetWindowTitle(app.window), "Night Almanac / Field Checklist"));
    size_t controls[3] = {0};
    int found = 0;
    for (size_t i = 0; i < app.view->layout.count; ++i) {
        const sb_command *c = &app.view->layout.commands[i];
        if (c->op == SB_CHECKBOX) {
            assert(found < 3 && c->node < app.view->doc.count);
            controls[found++] = c->node;
        }
    }
    assert(found == 3);
    assert(!app.view->doc.nodes[controls[0]].disabled &&
           !app.view->doc.nodes[controls[1]].disabled && app.view->doc.nodes[controls[2]].disabled);
    assert(sb_view_checked(app.view, controls[0]) == 0 &&
           sb_view_checked(app.view, controls[1]) == 1 &&
           sb_view_checked(app.view, controls[2]) == 0);
    const sb_command *before = find(app.view, SB_TEXT, "Read");
    const sb_command *after = find(app.view, SB_TEXT, "Return");
    assert(before && before->link && after && after->link);
    size_t first_link = before->link, last_link = after->link;
    capture(&app, dir, "checklist-wide");

    stroke(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == first_link && sb_view_focused_link(app.view) == first_link);
    stroke(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == controls[0] && !sb_view_focused_link(app.view));
    capture(&app, dir, "checklist-focused");
    int before_scroll = app.viewport.vertical.offset;
    key_event(&app, SDL_SCANCODE_SPACE, 0, true, false);
    assert(sb_view_checked(app.view, controls[0]) == 0 &&
           app.viewport.vertical.offset == before_scroll);
    focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    assert(!viewer_dispatch(&app, &focus));
    key_event(&app, SDL_SCANCODE_SPACE, 0, false, false);
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    assert(!viewer_dispatch(&app, &focus));
    assert(sb_view_checked(app.view, controls[0]) == 0 &&
           app.viewport.vertical.offset == before_scroll);
    assert(!sb_view_focus(app.view, controls[0]));
    key_event(&app, SDL_SCANCODE_SPACE, 0, true, false);
    assert(sb_view_checked(app.view, controls[0]) == 0);
    stroke(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == controls[1]);
    key_event(&app, SDL_SCANCODE_SPACE, 0, false, false);
    assert(sb_view_checked(app.view, controls[0]) == 0 &&
           sb_view_checked(app.view, controls[1]) == 1 &&
           app.viewport.vertical.offset == before_scroll);
    stroke(&app, SDL_SCANCODE_TAB, SDL_KMOD_SHIFT);
    assert(sb_view_focused(app.view) == controls[0]);
    key_event(&app, SDL_SCANCODE_SPACE, 0, true, false);
    key_event(&app, SDL_SCANCODE_SPACE, 0, true, true);
    assert(sb_view_checked(app.view, controls[0]) == 0 &&
           app.viewport.vertical.offset == before_scroll);
    key_event(&app, SDL_SCANCODE_SPACE, 0, false, false);
    assert(sb_view_checked(app.view, controls[0]) == 1);
    capture(&app, dir, "checklist-checked");
    stroke(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == controls[1] && !sb_view_focused_link(app.view));
    stroke(&app, SDL_SCANCODE_TAB, SDL_KMOD_SHIFT);
    assert(sb_view_focused(app.view) == controls[0]);
    stroke(&app, SDL_SCANCODE_TAB, 0);
    stroke(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == last_link && sb_view_focused_link(app.view) == last_link);
    stroke(&app, SDL_SCANCODE_TAB, SDL_KMOD_SHIFT);
    assert(sb_view_focused(app.view) == controls[1]);

    int x, y;
    point(&app, find(app.view, SB_TEXT, "Pack"), &x, &y);
    click(&app, x, y);
    assert(sb_view_focused(app.view) == controls[0] && sb_view_checked(app.view, controls[0]) == 0);
    point(&app, checkbox(&app, controls[0]), &x, &y);
    click(&app, x, y);
    assert(sb_view_checked(app.view, controls[0]) == 1);
    point(&app, checkbox(&app, controls[0]), &x, &y);
    drag(&app, x, y, app.page.frame.x, app.page.frame.y);
    assert(sb_view_checked(app.view, controls[0]) == 1);
    point(&app, find(app.view, SB_TEXT, "Bring"), &x, &y);
    click(&app, x, y);
    assert(sb_view_focused(app.view) == controls[1] && sb_view_checked(app.view, controls[1]) == 0);
    point(&app, checkbox(&app, controls[2]), &x, &y);
    click(&app, x, y);
    assert(sb_view_checked(app.view, controls[2]) == 0);
    stroke(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    resize(&app, 320, 260);
    assert(sb_view_checked(app.view, controls[0]) == 1 &&
           sb_view_checked(app.view, controls[1]) == 0 &&
           sb_view_checked(app.view, controls[2]) == 0);
    stroke(&app, SDL_SCANCODE_HOME, 0);
    assert(!sb_view_focus(app.view, 0));
    stroke(&app, SDL_SCANCODE_TAB, 0);
    stroke(&app, SDL_SCANCODE_TAB, 0);
    stroke(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused(app.view) == controls[1] && app.viewport.vertical.offset > 0);
    const sb_command *box = checkbox(&app, controls[1]);
    const sb_command *wrapped = find(app.view, SB_TEXT, "notebook");
    assert(box && wrapped && wrapped->y > box->y);
    point(&app, box, &x, &y);
    point(&app, wrapped, &x, &y);
    capture(&app, dir, "checklist-narrow");
    click(&app, x, y);
    assert(sb_view_checked(app.view, controls[1]) == 1 && sb_view_focused(app.view) == controls[1]);
    resize(&app, 800, 600);
    assert(sb_view_checked(app.view, controls[0]) == 1 &&
           sb_view_checked(app.view, controls[1]) == 1);
    viewer_close(&app);
    return 0;
}
