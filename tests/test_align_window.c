#include "site_window_helpers.h"

static const sb_command *word(const sb_view *view, const char *value) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_TEXT && c->text && !strcmp(c->text, value)) return c;
    }
    assert(!"missing word");
    return NULL;
}
static size_t id(const sb_view *view, const char *value) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, value)) return i;
    assert(!"missing id");
    return 0;
}
static const sb_command *fill(const sb_view *view, size_t node) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_FILL && c->node == node) return c;
    }
    assert(!"missing background");
    return NULL;
}
static void check_alignment(const sb_view *view) {
    const sb_command *boarding = word(view, "Boarding"), *notes = word(view, "notes");
    assert(boarding->link && boarding->link == notes->link && boarding->y == notes->y &&
           !strcmp(sb_view_link_href(view, boarding->link), "#boarding"));
    size_t nav = view->doc.nodes[boarding->link].parent;
    const sb_command *nav_box = fill(view, nav);
    int left = boarding->x - nav_box->x;
    int right = nav_box->x + nav_box->w - (notes->x + notes->w);
    assert(left >= 0 && right >= 0 && left - right >= -1 && left - right <= 1);

    const sb_command *time = word(view, "18:20"), *west = NULL;
    size_t time_p = view->doc.nodes[time->node].parent;
    size_t row = view->doc.nodes[time_p].parent;
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_TEXT && c->text && !strcmp(c->text, "West") &&
            view->doc.nodes[view->doc.nodes[c->node].parent].parent == row) {
            west = c;
            break;
        }
    }
    assert(west);
    const sb_command *row_box = fill(view, row);
    assert(west->x == row_box->x + sb_scaled(&view->layout, 8));
    assert(west->x < time->x && time->x + time->w <= row_box->x + row_box->w);
    assert(row_box->x + row_box->w - (time->x + time->w) == sb_scaled(&view->layout, 8));
}
static const sb_command *visible_top_link(const viewer *app) {
    for (size_t i = 0; i < app->view->layout.count; ++i) {
        const sb_command *c = &app->view->layout.commands[i];
        if (c->op == SB_TEXT && c->link && c->w > 0 && c->h > 0 &&
            !strcmp(sb_view_link_href(app->view, c->link), "#top") &&
            c->y >= app->viewport.vertical.offset &&
            c->y + c->h <= app->viewport.vertical.offset + app->page.frame.h) return c;
    }
    assert(!"return link not visible");
    return NULL;
}
static void click_run(viewer *app, const sb_command *c) {
    assert(sb_view_link_at(app->view, c->x + c->w / 2, c->y + 1) == c->link);
    click(app, app->page.frame.x + c->x + c->w / 2,
          app->page.frame.y + c->y - app->viewport.vertical.offset + 1);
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
    assert(!strcmp(sb_view_title(app.view), "Evening crossings"));
    check_alignment(app.view);
    uint64_t parses = app.view->parses;
    capture(&app, dir, "ferry-wide");
    resize(&app, 320, 480);
    check_alignment(app.view);
    capture(&app, dir, "ferry-narrow");
    const sb_command *boarding = word(app.view, "Boarding");
    assert(boarding->y >= app.viewport.vertical.offset &&
           boarding->y + boarding->h <= app.viewport.vertical.offset + app.page.frame.h);
    click_run(&app, boarding);
    int target = sb_view_fragment_y(app.view, "#boarding");
    assert(target >= 0 && target - app.viewport.vertical.offset >= 0 &&
           target - app.viewport.vertical.offset < app.page.frame.h);
    size_t ticket = id(app.view, "ticket");
    int x, y, w, h;
    assert(!sb_view_control_box(app.view, ticket, &x, &y, &w, &h));
    assert(y >= app.viewport.vertical.offset && y + h <= app.viewport.vertical.offset + app.page.frame.h);
    assert(sb_view_target_at(app.view, x + w / 2, y + h / 2) == ticket);
    click(&app, app.page.frame.x + x + w / 2,
          app.page.frame.y + y - app.viewport.vertical.offset + h / 2);
    assert(sb_view_checked(app.view, ticket) == 1);
    capture(&app, dir, "ferry-ticket");
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 125 && app.view->parses == parses);
    resize(&app, 360, 480);
    assert(sb_view_checked(app.view, ticket) == 1);
    key(&app, SDL_SCANCODE_END, 0);
    const sb_command *back = visible_top_link(&app);
    const sb_command *departures = word(app.view, "departures");
    assert(departures->link == back->link);
    size_t footer = app.view->doc.nodes[departures->link].parent;
    size_t main_node = app.view->doc.nodes[footer].parent;
    const sb_command *main_box = fill(app.view, main_node);
    assert(main_box->x + main_box->w - (departures->x + departures->w) ==
           sb_scaled(&app.view->layout, 12));
    capture(&app, dir, "ferry-bottom");
    click_run(&app, back);
    int top = sb_view_fragment_y(app.view, "#top");
    assert(top >= 0 && top - app.viewport.vertical.offset >= 0 &&
           top - app.viewport.vertical.offset < app.page.frame.h);
    assert(sb_view_checked(app.view, ticket) == 1 && app.view->parses == parses);
    capture(&app, dir, "ferry-top");
    viewer_close(&app);
    return 0;
}
