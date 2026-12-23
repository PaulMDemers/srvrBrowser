#include "site_window_helpers.h"

typedef struct { unsigned edits, changes, clicks; } history;

static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    history *h = context;
    if (event->phase == SB_AT_TARGET && sb_view_field_value(view, event->target)) {
        if (event->type == SB_INPUT) ++h->edits;
        if (event->type == SB_CHANGE) ++h->changes;
        if (event->type == SB_CLICK) ++h->clicks;
    }
    return 0;
}

static void send_text(viewer *app, bool preview, const char *text) {
    SDL_Event e = {0};
    if (preview) {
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

static void expect_selection(viewer *app, size_t a, size_t b) {
    size_t anchor, focus;
    assert(!sb_view_field_selection(app->view, app->editing, &anchor, &focus));
    assert(a == anchor && b == focus);
}

static void check_input_area(viewer *app) {
    int x, y, h, offset;
    SDL_Rect area;
    float scale = app->host.coordinate_scale;
    assert(!sb_view_field_cursor(app->view, &x, &y, &h));
    assert(SDL_GetTextInputArea(app->window, &area, &offset));
    assert(area.x + offset == (int)((x + app->page.frame.x) * scale));
    assert(area.y == (int)((y + app->page.frame.y - app->viewport.vertical.offset) * scale));
    assert(area.h == (int)(h * scale));
}

static void check_underline(viewer *app) {
    const struct desk_canvas *canvas = &app->host.canvas;
    for (size_t i = 0; i < app->view->layout.count; ++i) {
        const sb_command *box = &app->view->layout.commands[i];
        if (box->node != app->editing || box->op != SB_FIELD) continue;
        struct desk_rect line = {box->x, box->y + box->h - 3, box->w, 1};
        line = desk_canvas_physical_rect(canvas, line);
        int pixels = 0;
        for (int x = line.x; x < line.x + line.w; ++x)
            if (canvas->pixels[line.y * canvas->stride + x] == 0x205ca8) ++pixels;
        assert(pixels > 8);
        return;
    }
    assert(0);
}

static void window_focus(viewer *app, bool active) {
    SDL_Event e = {0};
    e.type = active ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
    e.window.windowID = SDL_GetWindowID(app->window);
    assert(!viewer_dispatch(app, &e));
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    history h = {0};
    assert(!viewer_open(&app, argv[1], 2));
    resize(&app, 800, 600);
    window_focus(&app, true);
    sb_view_set_event_handler(app.view, observe, &h);
    assert(!SDL_TextInputActive(app.window));
    assert(!strstr(sb_view_text(app.view), "Cedar"));
    unsigned reflows = app.view->reflows;
    const sb_command *label = find(app.view, SB_TEXT, "Where");
    const sb_command *box = find(app.view, SB_FIELD, NULL);
    assert(label && box);
    click(&app, label->x + 1, label->y + 1);
    size_t place = app.editing;
    assert(place && place == box->node && h.clicks == 1 && SDL_TextInputActive(app.window));
    assert(!strcmp(sb_view_field_value(app.view, place), "Cedar Point"));
    SDL_Event foreign = {0};
    foreign.type = SDL_EVENT_TEXT_INPUT;
    foreign.text.windowID = SDL_GetWindowID(app.window) + 1;
    foreign.text.text = "ignore";
    assert(!viewer_dispatch(&app, &foreign) && h.edits == 0);
    capture(&app, dir, "logbook-focused");
    check_input_area(&app);
    int y = box->y + box->h / 2;
    drag(&app, box->x + 4, y, box->x + box->w - 4, y);
    expect_selection(&app, 0, 11);
    assert(!sb_view_selection(app.view, NULL));
    send_text(&app, false, "Summit");
    key(&app, SDL_SCANCODE_LEFT, SDL_KMOD_SHIFT);
    expect_selection(&app, 6, 5);
    key(&app, SDL_SCANCODE_BACKSPACE, 0);
    key(&app, SDL_SCANCODE_HOME, 0);
    key(&app, SDL_SCANCODE_DELETE, 0);
    assert(!strcmp(sb_view_field_value(app.view, place), "ummi"));
    key(&app, SDL_SCANCODE_A, SDL_KMOD_GUI);
    send_text(&app, false, "Lake Shore");
    assert(h.edits == 4 && !h.changes && app.view->reflows == reflows);
    key(&app, SDL_SCANCODE_TAB, 0);
    size_t sight = app.editing;
    assert(sight && sight != place && h.changes == 1);
    assert(!strcmp(sb_view_element_id(app.view, sight), "sight"));
    int scroll = app.viewport.vertical.offset;
    key(&app, SDL_SCANCODE_SPACE, 0);
    assert(app.viewport.vertical.offset == scroll);
    send_text(&app, false, "Moon over ");
    send_text(&app, true, "東京");
    assert(app.preediting && app.view->composing && !strcmp(app.view->preview.data, "Moon over 東京"));
    assert(!strcmp(sb_view_field_value(app.view, sight), "Moon over ") && h.edits == 5);
    capture(&app, dir, "logbook-preview");
    check_input_area(&app);
    check_underline(&app);
    key(&app, SDL_SCANCODE_BACKSPACE, 0);
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    assert(!app.preediting && !app.view->composing && h.edits == 5);
    send_text(&app, true, "京都");
    window_focus(&app, false);
    assert(!SDL_TextInputActive(app.window) && !app.view->composing);
    send_text(&app, false, "ignored");
    window_focus(&app, true);
    assert(app.editing == sight && SDL_TextInputActive(app.window) && h.edits == 5);
    send_text(&app, true, "東京");
    send_text(&app, false, "東京");
    assert(!app.preediting && !app.view->composing && h.edits == 6);
    assert(!strcmp(sb_view_field_value(app.view, sight), "Moon over 東京"));
    send_text(&app, false, "e\xcc\x81");
    key(&app, SDL_SCANCODE_BACKSPACE, 0);
    assert(!strcmp(sb_view_field_value(app.view, sight), "Moon over 東京"));
    key(&app, SDL_SCANCODE_HOME, SDL_KMOD_SHIFT);
    capture(&app, dir, "logbook-selection");
    /* Never read or replace the desktop clipboard during a Cocoa test. */
    if (!strcmp(SDL_GetCurrentVideoDriver(), "dummy")) {
        key(&app, SDL_SCANCODE_C, SDL_KMOD_GUI);
        char *copy = SDL_GetClipboardText();
        assert(copy && !strcmp(copy, "Moon over 東京"));
        SDL_free(copy);
        key(&app, SDL_SCANCODE_X, SDL_KMOD_GUI);
        assert(!*sb_view_field_value(app.view, sight));
        assert(SDL_SetClipboardText("Moon over\r\n 東京"));
        key(&app, SDL_SCANCODE_V, SDL_KMOD_GUI);
        assert(!strcmp(sb_view_field_value(app.view, sight), "Moon over 東京"));
    }
    key(&app, SDL_SCANCODE_END, 0);
    send_text(&app, true, "...");
    resize(&app, 320, 380);
    assert(!app.preediting && !app.view->composing);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 110 && app.editing == sight && app.view->parses == 1);
    assert(!strcmp(sb_view_field_value(app.view, place), "Lake Shore"));
    send_text(&app, false, " beyond the old pine trees");
    int x, top, height;
    assert(!sb_view_field_cursor(app.view, &x, &top, &height) && x > 0 && x < 320 && height > 0);
    assert(app.view->field_scroll > 0);
    capture(&app, dir, "logbook-narrow");
    resize(&app, 320, 160);
    assert(app.viewport.vertical.offset > 0 && app.editing == sight);
    assert(top >= app.viewport.vertical.offset && top + height <= app.viewport.vertical.offset + 160);
    key(&app, SDL_SCANCODE_PAGEUP, 0);
    assert(app.viewport.vertical.offset < top + height - 160);
    send_text(&app, false, ".");
    assert(top >= app.viewport.vertical.offset && top + height <= app.viewport.vertical.offset + 160);
    capture(&app, dir, "logbook-compact");
    check_input_area(&app);
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(app.editing == place && h.changes == 2);
    send_text(&app, true, "test");
    key(&app, SDL_SCANCODE_F, SDL_KMOD_GUI);
    assert(app.finding && !app.editing && !app.view->composing && SDL_TextInputActive(app.window));
    send_text(&app, false, "sky");
    assert(!strcmp(app.find.text.data, "sky"));
    assert(!strcmp(sb_view_field_value(app.view, place), "Lake Shore"));
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    assert(!app.finding && !SDL_TextInputActive(app.window));
    viewer_close(&app);
    return 0;
}
