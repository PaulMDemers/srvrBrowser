#include "site_window_helpers.h"

static const char recording[] = "WestRidge_OrchardGate_20261107_061500_Sparrows.wav";

/* The recording is one link even when it covers multiple visual lines. */
static const sb_command *check_recording(sb_view *v, bool split, sb_ax_handle *handle) {
    const sb_command *first = NULL, *last = NULL;
    size_t used = 0;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op != SB_TEXT || !c->link || strcmp(sb_view_link_href(v, c->link), "#recording"))
            continue;
        if (!first) first = c;
        if (last) assert(last->y < c->y && last->link == c->link);
        assert(c->text_offset == first->text_offset + used && !c->fully_clipped);
        size_t length = strlen(c->text);
        assert(length && length <= strlen(recording) - used);
        assert(!memcmp(recording + used, c->text, length));
        assert(sb_view_link_at(v, c->x, c->y) == c->link);
        assert(sb_view_link_at(v, c->x + c->w - 1, c->y) == c->link);
        used += length;
        last = c;
    }
    assert(first && used == strlen(recording) && (first != last) == split);
    assert(!sb_view_ax_prepare(v));
    sb_ax_node node;
    if (!handle->owner) {
        for (size_t i = 0; i < sb_view_ax_count(v); ++i) {
            assert(!sb_view_ax_at(v, i, &node));
            if (node.role == SB_AX_LINK && node.handle.node == first->link)
                *handle = node.handle;
        }
    }
    assert(handle->owner && !sb_view_ax_get(v, *handle, &node));
    assert(!strcmp(node.name, recording));
    assert(node.y == first->y && node.h == last->y + last->h - first->y);
    return last;
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *dir = argc == 3 ? argv[2] : NULL;
    viewer app;
    sb_ax_handle link = {0};
    assert(!viewer_open(&app, argv[1], 2));
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(app.window);
    assert(!viewer_dispatch(&app, &focus));
    check_recording(app.view, false, &link);
    capture(&app, dir, "record-wide");
    resize(&app, 320, 480);
    const sb_command *last = check_recording(app.view, true, &link);
    capture(&app, dir, "record-narrow");
    int start = sb_view_link_y(app.view, link.node);
    assert(start >= 0 && start < last->y);
    drag(&app, last->x + 1, start + 2, last->x + last->w - 1, last->y + 2);
    selected(&app, recording);
    capture(&app, dir, "record-selection");
    resize(&app, 800, 600);
    check_recording(app.view, false, &link);
    selected(&app, recording);
    resize(&app, 320, 480);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
    assert(sb_view_zoom(app.view) == 125);
    check_recording(app.view, true, &link);
    selected(&app, recording);
    capture(&app, dir, "record-zoom");
    key(&app, SDL_SCANCODE_0, SDL_KMOD_GUI);
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    key(&app, SDL_SCANCODE_F, SDL_KMOD_GUI);
    SDL_Event query = {0};
    query.type = SDL_EVENT_TEXT_INPUT;
    query.text.windowID = SDL_GetWindowID(app.window);
    query.text.text = "OrchardGate_20261107_061500";
    assert(!viewer_dispatch(&app, &query));
    assert(app.finding && !app.no_match);
    selected(&app, query.text.text);
    capture(&app, dir, "record-find");
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    key(&app, SDL_SCANCODE_HOME, 0);
    last = check_recording(app.view, true, &link);
    click(&app, last->x + last->w / 2, last->y + 2);
    assert(app.viewport.vertical.offset > 0);
    int target = sb_view_fragment_y(app.view, "#recording") - app.viewport.vertical.offset;
    assert(target >= 0 && target < app.page.frame.h);
    capture(&app, dir, "record-target");
    const char *folder = "Relevés/CrêteOuest/Novembre/EntréeDuVerger/Moineaux/Prise03";
    const char *plain = sb_view_text(app.view);
    const char *path = strstr(plain, folder);
    assert(path);
    size_t start_byte = (size_t)(path - plain);
    assert(sb_view_text_y(app.view, start_byte + strlen(folder) - 1) >
           sb_view_text_y(app.view, start_byte));
    key(&app, SDL_SCANCODE_F, SDL_KMOD_GUI);
    query.text.text = "Novembre/EntréeDuVerger";
    assert(!viewer_dispatch(&app, &query));
    assert(app.finding && !app.no_match);
    selected(&app, query.text.text);
    capture(&app, dir, "record-folder");
    key(&app, SDL_SCANCODE_ESCAPE, 0);
    resize(&app, 800, 600);
    selected(&app, query.text.text);
    assert(sb_view_text_y(app.view, start_byte + strlen(folder) - 1) ==
           sb_view_text_y(app.view, start_byte));
    assert(app.view->parses == 1);
    viewer_close(&app);
    return 0;
}
