#include "site_window_helpers.h"

/* The centered crop used to lose the sun on the narrow page at 125%.
 * Require sky on both sides of the orange disc in the presented image. */
static void check_sun(viewer *app) {
    struct desk_canvas *canvas = &app->host.canvas;
    const sb_command *img = find(app->view, SB_IMAGE, NULL);
    struct desk_rect bounds = desk_canvas_physical_rect(canvas, (struct desk_rect){
        img->x, img->y + app->page.frame.y, img->w, img->h});
    assert(!app->viewport.vertical.offset && bounds.x >= 0 && bounds.y >= 0);
    assert(bounds.x + bounds.w <= desk_canvas_pixel_width(canvas));
    assert(bounds.y + bounds.h / 2 <= desk_canvas_pixel_height(canvas));
    int first = bounds.w, last = -1;
    for (int y = 0; y < bounds.h / 2; ++y) {
        const uint32_t *row = canvas->pixels + (size_t)(y + bounds.y) * canvas->stride + bounds.x;
        for (int x = 0; x < bounds.w; ++x) if (row[x] == 0xe6a467) {
            if (x < first) first = x;
            if (x > last) last = x;
        }
    }
    assert(first > bounds.w / 2 && last > first && last < bounds.w - 1);
}

static void check_figure(viewer *app) {
    sb_view *v = app->view;
    const sb_command *image = find(v, SB_IMAGE, NULL);
    const sb_command *route = find(v, SB_TEXT, "Route");
    const sb_command *caption = find(v, SB_TEXT, "4.2");
    const sb_command *plate = find(v, SB_TEXT, "PLATE");
    assert(image && image->link && route && route->link && caption);
    assert(!strcmp(sb_view_link_href(v, route->link), "#route"));
    assert(!strcmp(sb_view_link_href(v, image->link), "framing.html"));
    assert(route->text_offset < caption->text_offset);
    if (app->page.frame.w * 100 <= 240 * sb_view_zoom(v)) {
        assert(!plate && route->y + route->h < caption->y);
    } else {
        assert(plate && plate->y < caption->y && caption->y == route->y);
        assert(caption->text_offset < plate->text_offset);
        assert(!sb_view_link_at(v, plate->x, plate->y));
    }
    assert(sb_view_link_at(v, route->x - 1, route->y) == route->link);
    assert(sb_view_link_at(v, image->x + image->w / 2, image->y + 2) == image->link);
    assert(!sb_view_link_at(v, caption->x, caption->y));
    assert(sb_view_caret_at(v, route->x, route->y + 1) == route->text_offset);
    assert(sb_view_caret_at(v, caption->x, caption->y + 1) == caption->text_offset);
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    assert(!viewer_open_site(&app, argv[1], "ridge.html", 2));
    assert(!*sb_site_message(app.site) && app.view->layout.paint_order);
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(app.window);
    assert(!viewer_dispatch(&app, &focus));
    check_figure(&app);
    capture(&app, dir, "ridge");
    check_sun(&app);
    resize(&app, 320, 450);
    check_figure(&app);
    capture(&app, dir, "ridge-narrow");
    check_sun(&app);
    const sb_command *caption = find(app.view, SB_TEXT, "4.2");
    click(&app, caption->x + 2, app.page.frame.y + caption->y + 2);
    assert(!strcmp(sb_site_path(app.site), "ridge.html") && !app.navigation[0].enabled);
    const sb_command *link = find(app.view, SB_TEXT, "Route");
    click(&app, link->x - 2, app.page.frame.y + link->y + 2);
    assert(app.viewport.vertical.offset > 0 &&
           app.viewport.vertical.offset == sb_view_fragment_y(app.view, "#route"));
    capture(&app, dir, "ridge-trail");
    key(&app, SDL_SCANCODE_LEFTBRACKET, SDL_KMOD_GUI);
    assert(!app.viewport.vertical.offset);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 125 && app.view->parses == 1);
    check_figure(&app);
    capture(&app, dir, "ridge-zoom");
    check_sun(&app);
    key(&app, SDL_SCANCODE_F, SDL_KMOD_GUI);
    SDL_Event input = {0};
    input.type = SDL_EVENT_TEXT_INPUT;
    input.text.windowID = SDL_GetWindowID(app.window);
    input.text.text = "PLATE";
    assert(!viewer_dispatch(&app, &input));
    assert(app.finding && !app.no_match && sb_view_selection(app.view, NULL));
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 150 && app.no_match && !sb_view_selection(app.view, NULL));
    resize(&app, 361, 570);
    check_figure(&app);
    assert(!app.no_match && sb_view_selection(app.view, NULL));
    resize(&app, 320, 570);
    assert(app.no_match && !sb_view_selection(app.view, NULL));
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    key(&app, SDL_SCANCODE_HOME, 0);
    check_figure(&app);
    capture(&app, dir, "ridge-150");
    check_sun(&app);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 175 && app.view->parses == 1);
    check_figure(&app);
    capture(&app, dir, "ridge-175");
    check_sun(&app);
    link = find(app.view, SB_TEXT, "Route");
    assert(link->y + link->h < app.page.frame.h);
    click(&app, link->x + 2, app.page.frame.y + link->y + 2);
    assert(app.viewport.vertical.offset == sb_view_fragment_y(app.view, "#route"));
    key(&app, SDL_SCANCODE_LEFTBRACKET, SDL_KMOD_GUI);
    assert(!app.viewport.vertical.offset);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 200);
    check_figure(&app);
    capture(&app, dir, "ridge-200");
    check_sun(&app);
    resize(&app, 320, 780);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 300 && app.view->parses == 1);
    check_figure(&app);
    capture(&app, dir, "ridge-300");
    check_sun(&app);
    key(&app, SDL_SCANCODE_0, SDL_KMOD_GUI);
    resize(&app, 320, 450);
    check_figure(&app);
    assert(!sb_view_focus_link(app.view, 0));
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused_link(app.view) == find(app.view, SB_TEXT, "Route")->link);
    capture(&app, dir, "ridge-focus");
    key(&app, SDL_SCANCODE_TAB, 0);
    assert(sb_view_focused_link(app.view) == find(app.view, SB_IMAGE, NULL)->link);
    key(&app, SDL_SCANCODE_RETURN, 0);
    assert(!strcmp(sb_site_path(app.site), "framing.html") && !app.view->layout.paint_order);
    key(&app, SDL_SCANCODE_LEFTBRACKET, SDL_KMOD_GUI);
    assert(!strcmp(sb_site_path(app.site), "ridge.html"));
    check_figure(&app);
    const sb_command *image = find(app.view, SB_IMAGE, NULL);
    click(&app, image->x + image->w / 2, app.page.frame.y + image->y + 12);
    assert(!strcmp(sb_site_path(app.site), "framing.html"));
    viewer_close(&app);
    return 0;
}
