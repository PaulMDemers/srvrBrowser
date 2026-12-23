#include "site_window_helpers.h"
#include <srvros/desk_text.h>

typedef struct {
    size_t select;
    unsigned clicks, inputs, changes;
    bool prevent;
} logbook;

static unsigned observe(void *context, const sb_view *v, const sb_event *event) {
    logbook *log = context;
    if (event->target == log->select && event->phase == SB_AT_TARGET) {
        assert(sb_view_selected_index(v, log->select) < 7);
        if (event->type == SB_CLICK) {
            ++log->clicks;
            if (log->prevent) return SB_PREVENT_DEFAULT;
        } else if (event->type == SB_INPUT) {
            assert(log->inputs == log->changes);
            ++log->inputs;
        } else if (event->type == SB_CHANGE) {
            assert(log->inputs == log->changes + 1);
            ++log->changes;
        }
    }
    return 0;
}

static void focus(viewer *app, bool active) {
    SDL_Event e = {0};
    e.type = active ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
    e.window.windowID = SDL_GetWindowID(app->window);
    assert(!viewer_dispatch(app, &e));
}

static void row_click(viewer *app, unsigned index) {
    struct desk_rect row = desk_popup_row(&app->picker, index);
    assert(row.w > 0 && row.h > 0);
    click(app, row.x + row.w / 2, row.y + row.h / 2);
}

static void control_click(viewer *app, size_t target) {
    int x, y, w, h;
    assert(!sb_view_control_box(app->view, target, &x, &y, &w, &h));
    y -= app->viewport.vertical.offset;
    assert(y >= 0 && y + h <= app->page.frame.h);
    click(app, x + w / 2, y + h / 2);
}

/* Two equally long Japanese names must paint differently, including on
 * a popup that would otherwise use a single missing-glyph placeholder. */
static void check_native_rows(viewer *app) {
    /* Segmentation also works on the atlas. These rows need native glyphs. */
    if (!app->view->run_advance) return;
    const struct desk_canvas *c = &app->host.canvas;
    struct desk_rect a = desk_canvas_physical_rect(c, desk_popup_row(&app->picker, 2));
    struct desk_rect b = desk_canvas_physical_rect(c, desk_popup_row(&app->picker, 3));
    assert(a.h == b.h && a.h && a.w == b.w);
    int changed = 0;
    for (int y = 0; y < a.h; ++y)
        for (int x = 0; x < a.w; ++x)
            if (c->pixels[(a.y + y) * c->stride + a.x + x] !=
                c->pixels[(b.y + y) * c->stride + b.x + x]) ++changed;
    assert(changed > 20);
}

static void check_long_options(viewer *app, const char *dir) {
    const char *label = "A deliberately long option covering 東京 and a valley";
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<div style='padding:20px'><p><label for=town>Location</label></p>"
        "<select id=town><option value='42'>%s<option><option>東京<option>京都"
        "<option disabled>札幌</select></div>", label);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view_set_event_handler(app->view, NULL, NULL);
    assert(!sb_view_load_html(app->view, html, (size_t)n));
    resize(app, 440, 260);
    key(app, SDL_SCANCODE_TAB, 0);
    key(app, SDL_SCANCODE_RETURN, 0);
    size_t target = app->picker_target;
    assert(target && app->picker.opened);
    const char *display = app->picker.items[0].label;
    assert(strstr(display, "...") && desk_text_utf8_valid(display, strlen(display)));
    assert(!strcmp(sb_view_option_label(app->view, target, 0), label));
    assert(!strcmp(sb_view_option_value(app->view, target, 0), "42"));
    assert(!strcmp(app->picker.items[1].label, "(empty)"));
    capture(app, dir, "conditions-names");
    check_native_rows(app);
    row_click(app, 1);
    assert(sb_view_selected_index(app->view, target) == 1);
    assert(!strcmp(sb_view_option_value(app->view, target, 1), ""));
    key(app, SDL_SCANCODE_SPACE, 0);
    row_click(app, 2);
    assert(!strcmp(sb_view_option_value(app->view, target, 2), "東京"));
    capture(app, dir, "conditions-tokyo");
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    assert(!viewer_open(&app, argv[1], 2));
    resize(&app, 800, 600);
    focus(&app, true);
    const sb_command *box = find(app.view, SB_CHOICE, NULL);
    const sb_command *label = find(app.view, SB_TEXT, "Cloud");
    assert(box && label && !strstr(sb_view_text(app.view), "Scattered"));
    size_t sky = box->node;
    logbook log = {.select = sky};
    sb_view_set_event_handler(app.view, observe, &log);
    assert(sb_view_option_count(app.view, sky) == 7 && sb_view_selected_index(app.view, sky) == 2);
    capture(&app, dir, "conditions-wide");

    key(&app, SDL_SCANCODE_TAB, 0);
    assert(SDL_TextInputActive(app.window));
    size_t site = app.editing;
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(!SDL_TextInputActive(app.window) && sb_view_focused(app.view) == sky);
    key(&app, SDL_SCANCODE_SPACE, 0);
    assert(app.picker.opened && app.picker_target == sky && app.picker.selected == 2);
    assert(app.picker.items[2].flags & DESK_MENU_CHECKED);
    assert(app.picker.items[1].flags & DESK_MENU_DISABLED);
    capture(&app, dir, "conditions-open");
    key(&app, SDL_SCANCODE_UP, 0);
    assert(app.picker.selected == 0 && sb_view_selected_index(app.view, sky) == 2);
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    assert(!desk_popup_active(&app.picker) && sb_view_selected_index(app.view, sky) == 2 &&
           !log.inputs && !log.changes);
    key(&app, SDL_SCANCODE_DOWN, SDL_KMOD_ALT);
    key(&app, SDL_SCANCODE_UP, 0);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!app.picker.opened && sb_view_selected_index(app.view, sky) == 0 && log.changes == 1);
    key(&app, SDL_SCANCODE_DOWN, 0);
    assert(sb_view_selected_index(app.view, sky) == 2 && log.changes == 2);

    log.prevent = true;
    control_click(&app, sky);
    assert(!app.picker.opened && log.clicks == 3);
    log.prevent = false;
    click(&app, label->x + 1, label->y + 1);
    assert(app.picker.opened && app.picker.selected == 2 && log.clicks == 4);
    row_click(&app, 1);
    assert(app.picker.opened && log.changes == 2);
    row_click(&app, 4);
    assert(!app.picker.opened && sb_view_selected_index(app.view, sky) == 4 && log.changes == 3);
    assert(!strcmp(sb_view_option_value(app.view, sky, 4), "overcast"));
    capture(&app, dir, "conditions-confirmed");
    control_click(&app, sky);
    assert(app.picker.selected == 4);
    control_click(&app, site);
    assert(!desk_popup_active(&app.picker) && !app.editing && sb_view_focused(app.view) == sky);
    assert(log.changes == 3);
    control_click(&app, site);
    assert(app.editing == site);
    control_click(&app, sky);
    assert(app.picker.opened && !app.editing && !SDL_TextInputActive(app.window));
    key(&app, SDL_SCANCODE_TAB, 0);
    size_t moon = sb_view_focused(app.view);
    assert(!app.picker.opened && sb_view_checked(app.view, moon) == 0);
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(app.editing == site); /* disabled select skipped */
    key(&app, SDL_SCANCODE_TAB, 0);
    key(&app, SDL_SCANCODE_RETURN, 0);
    key(&app, SDL_SCANCODE_HOME, 0);
    focus(&app, false);
    assert(!app.picker.opened && sb_view_selected_index(app.view, sky) == 4);
    focus(&app, true);
    key(&app, SDL_SCANCODE_RETURN, 0);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(!app.picker.opened && sb_view_zoom(app.view) == 110);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(app.picker.opened);
    resize(&app, 320, 160);
    assert(!app.picker.opened && sb_view_selected_index(app.view, sky) == 4);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(app.picker.opened && app.picker.selected == 4 && app.picker.scroll.offset > 0);
    int scroll = app.viewport.vertical.offset;
    SDL_Event wheel = {0};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.windowID = SDL_GetWindowID(app.window);
    wheel.wheel.y = -6;
    assert(!viewer_dispatch(&app, &wheel));
    assert(app.viewport.vertical.offset == scroll && app.picker.scroll.offset > 0);
    key(&app, SDL_SCANCODE_END, 0);
    assert(app.picker.selected == 6);
    capture(&app, dir, "conditions-scroll");
    row_click(&app, 6);
    assert(sb_view_selected_index(app.view, sky) == 6 && log.changes == 4);
    assert(!desk_popup_active(&app.picker) && app.view->parses == 1);
    capture(&app, dir, "conditions-narrow");
    check_long_options(&app, dir);
    viewer_close(&app);
    return 0;
}
