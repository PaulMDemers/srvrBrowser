#include "viewer.h"
#include "local.h"
#ifdef SB_APPKIT
#include "appkit.h"
#endif
#ifdef SB_LOOPBACK
#include <srvr_browser/curl.h>
#include <curl/curl.h>
#endif
#ifdef SB_CORETEXT
#include <srvr_browser/coretext.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <math.h>
#include <string.h>

static int load_file(sb_view *view, const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        return -1;
    }
    size_t limit = sb_default_limits().input_bytes;
    unsigned char *data = malloc(limit + 1);
    int status = -1;
    if (!data) {
        fprintf(stderr, "%s: out of memory\n", path);
    } else {
        size_t n = fread(data, 1, limit + 1, file);
        if (ferror(file)) fprintf(stderr, "%s: read failed (%s)\n", path, strerror(errno));
        else if (sb_view_load_html(view, data, n))
            fprintf(stderr, "%s: %s\n", path, sb_view_error(view));
        else status = 0;
    }
    free(data);
    fclose(file);
    return status;
}

static void draw(struct desk_canvas *canvas, struct desk_rect frame, void *context) {
    viewer *app = context;
    app->paint_error = sb_srvrui_paint(app->view, canvas, frame, app->viewport.vertical.offset);
}

enum { BACK, FORWARD, RELOAD, OPEN_LINK, SEND_FORM, BAR_HEIGHT = 44, FIND_HEIGHT = 80, NOTICE_HEIGHT = 36 };
static bool bar_event(viewer *app, struct desk_widget_event event);

static void configure_bar(viewer *app) {
    int x = 8;
    bool compact = app->host.canvas.width < 440;
    const int widths[] = {compact ? 32 : 58, compact ? 32 : 84, 70};
    for (int i = BACK; i <= RELOAD; ++i) {
        bool enabled = i == RELOAD || sb_site_can_move(app->site, i == BACK ? -1 : 1);
        struct desk_rect r = {x, 7, widths[i], 30};
        desk_button_configure(&app->navigation[i], r, enabled);
        desk_button_centered(&app->navigation[i], 1);
        x += widths[i] + 5;
    }
}

static void draw_bar(viewer *app) {
    struct desk_canvas *c = &app->host.canvas;
    const struct desk_theme *theme = &desk_theme_silver;
    bool compact = c->width < 440;
    const char *labels[] = {compact ? "<" : "Back", compact ? ">" : "Forward",
                            app->loading ? "Stop" : app->retry ? "Retry" : "Reload"};
    desk_fill(c, (struct desk_rect){0, 0, c->width, BAR_HEIGHT}, theme->surface);
    desk_fill(c, (struct desk_rect){0, BAR_HEIGHT - 1, c->width, 1}, theme->border);
    for (int i = BACK; i <= RELOAD; ++i)
        desk_button_draw(c, &app->navigation[i], labels[i], theme);
    int left = app->navigation[RELOAD].frame.x + app->navigation[RELOAD].frame.w + 10;
    int height = theme->body->line_height;
    struct desk_rect address = {left, (BAR_HEIGHT - height) / 2, c->width - left - 6, height};
    const char *message = sb_site_message(app->site);
    const char *label = sb_site_path(app->site);
#ifdef SB_LOOPBACK
    char address_text[3200];
    if (app->transport) {
        if (app->loading) label = app->last_action == SEND_FORM ? "Sending form..." : "Loading...";
        else if (app->last_action == SEND_FORM) {
            /* Stop ends our wait. It cannot undo a server-side action. */
            snprintf(address_text, sizeof address_text, "Delivery unknown. %s",
                     *message ? message : "Stopped waiting.");
            message = desk_text_width(theme->body, address_text) <= address.w
                ? address_text : "Delivery unknown";
        } else if (app->retry && !*message) label = "Stopped";
        else if (!sb_site_current_url(app->site, address_text, sizeof address_text))
            label = address_text;
    }
#endif
    if (!*message && sb_view_zoom(app->view) != 100) {
        char level[12];
        snprintf(level, sizeof(level), "%d%%", sb_view_zoom(app->view));
        address.w -= 56;
        desk_label_draw(c, (struct desk_rect){c->width - 56, address.y, 52, height},
                        theme->body, level, theme->muted);
    }
    if (address.w > 0)
        desk_label_ellipsis(c, address, theme->body,
                            *message ? message : label,
                            *message ? 0x963d22 : theme->text);
}

/* Local dispatch is synchronous. The provider boundary also supports delayed
 * and reordered completions from embedders on the owning thread. */
static int load_site(viewer *app, int status) {
    sb_request request;
    while (status == 1 && sb_site_next(app->site, &request)) {
        unsigned char *bytes = NULL;
        size_t length = 0;
        if (local_read(app->root_fd, request.path, request.limit, &bytes, &length))
            fprintf(stderr, "Cannot read site resource: %s\n", request.path);
        status = sb_site_complete(app->site, &request, bytes, length);
        free(bytes);
    }
    return status;
}

static int page_frame(viewer *app) {
    int top = app->site ? BAR_HEIGHT : 0;
    int bottom = app->finding ? FIND_HEIGHT : app->form_notice[0] ? NOTICE_HEIGHT : 0;
    struct desk_rect frame = {0, top, app->host.canvas.width, app->host.canvas.height - top - bottom};
    if (desk_viewport_configure(&app->viewport, frame, frame.w, sb_view_height(app->view), 0) ||
        !desk_graphics_configure(&app->page, frame, draw, app)) {
        SDL_SetError("Cannot configure page viewport");
        return -1;
    }
    app->reveal_field = app->dirty = true;
    return 0;
}

static int resize(viewer *app) {
    int w = app->host.canvas.width, h = app->host.canvas.height;
    if (app->site) {
        configure_bar(app);
        bar_event(app, (struct desk_widget_event){.type = DESK_WIDGET_CANCEL});
    }
    if (app->finding) {
        int left = w >= 290 ? 100 : 8;
        desk_searchbar_configure(&app->find,
            (struct desk_rect){left, h - FIND_HEIGHT + 8, w - left - 8, 64}, 1);
    }
    sb_scroll_position reading = sb_view_capture_scroll(app->view, app->viewport.vertical.offset);
    if (sb_view_layout(app->view, w)) {
        SDL_SetError("%s", sb_view_error(app->view));
        return -1;
    }
    if (page_frame(app)) return -1;
    desk_scrollbar_set(&app->viewport.vertical, sb_view_restore_scroll(app->view, reading));
    desk_ui_layout_changed(&app->ui);
    app->reveal_field = app->dirty = true;
    return srvrui_sdl3_sync_text_input(&app->host);
}

int viewer_open(viewer *app, const char *path, unsigned density) {
    return viewer_open_site(app, NULL, path, density);
}

int viewer_init_view(viewer *app) {
    *app = (viewer){.root_fd = -1};
#ifdef SB_CORETEXT
    app->view = sb_srvrui_create_coretext(NULL);
#else
    app->view = sb_srvrui_create(NULL);
#endif
    if (!app->view) {
        fprintf(stderr, "Unable to allocate browser view\n");
        return -1;
    }
    return 0;
}

int viewer_open_window(viewer *app, unsigned density) {
    if (!SDL_Init(SDL_INIT_VIDEO)) goto failed;
    const char *title = sb_view_title(app->view);
#ifdef SB_APPKIT
    if (!SDL_strcmp(SDL_GetCurrentVideoDriver(), "cocoa"))
        app->window = viewer_mac_window(app, title);
    else
#endif
        app->window = SDL_CreateWindow(*title ? title : "srvrBrowser",
                                       VIEWER_INITIAL_WIDTH, VIEWER_INITIAL_HEIGHT,
                                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!app->window) goto failed;
    if (!SDL_SetWindowMinimumSize(app->window, 320, 160)) goto failed;
    desk_ui_init(&app->ui);
    desk_searchbar_init(&app->find);
    desk_popup_init(&app->picker);
    desk_ui_set_viewport(&app->ui, &app->viewport);
    if (srvrui_sdl3_init(&app->host, app->window, &app->ui)) goto failed;
    if (!density) density = SDL_GetWindowPixelDensity(app->window) >= 2.0f ? 2 : 1;
    if (density == 2 && srvrui_sdl3_set_density(&app->host, 2)) goto failed;
    if (resize(app)) goto failed;
    if (app->site) desk_scrollbar_set(&app->viewport.vertical, sb_site_scroll(app->site));
    app->ibeam = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_TEXT);
    app->hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
    return 0;
failed:
    fprintf(stderr, "Cannot open viewer: %s\n", SDL_GetError());
    return -1;
}

int viewer_open_site(viewer *app, const char *root, const char *path, unsigned density) {
    if (viewer_init_view(app)) return -1;
    if (root) {
        app->root_fd = local_open_root(root);
        if (app->root_fd < 0 || !(app->site = sb_site_create(app->view))) {
            fprintf(stderr, "Cannot open site root: %s\n", root);
            return -1;
        }
        if (load_site(app, sb_site_open(app->site, path, 0))) {
            fprintf(stderr, "%s: %s\n", path, sb_site_message(app->site));
            return -1;
        }
    } else if (load_file(app->view, path)) return -1;
    return viewer_open_window(app, density);
}

#ifdef SB_LOOPBACK
int viewer_open_loopback(viewer *app, unsigned port, const char *ca_file, const char *path, unsigned density) {
    static const char initial[] = "<title>srvrBrowser</title><body></body>";
    if (viewer_init_view(app)) return -1;
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) return -1;
    app->curl_initialized = true;
    app->site = sb_site_create_loopback(app->view, port);
    app->transport = sb_curl_create(app->site, ca_file, 5000);
    if (!app->transport || sb_view_load_html(app->view, initial, sizeof initial - 1) ||
        sb_site_open(app->site, path, 0) != 1) {
        fprintf(stderr, "Cannot start loopback site: %s\n", sb_site_message(app->site));
        return -1;
    }
    app->loading = true;
    app->last_action = OPEN_LINK;
    snprintf(app->last_href, sizeof app->last_href, "%s", path);
    return viewer_open_window(app, density);
}
#endif

static unsigned scroll_key(viewer *app, const SDL_KeyboardEvent *key) {
    if (!app->ui.active || key->windowID != SDL_GetWindowID(app->window)) return 0;
    int page = app->viewport.clip.h;
    int delta;
    switch (key->scancode) {
        case SDL_SCANCODE_UP:       delta = -32; break;
        case SDL_SCANCODE_DOWN:     delta = 32; break;
        case SDL_SCANCODE_PAGEUP:   delta = -page; break;
        case SDL_SCANCODE_PAGEDOWN: delta = page; break;
        case SDL_SCANCODE_SPACE:    delta = key->mod & SDL_KMOD_SHIFT ? -page : page; break;
        case SDL_SCANCODE_HOME:     delta = -sb_view_height(app->view); break;
        case SDL_SCANCODE_END:      delta = sb_view_height(app->view); break;
        default: return 0;
    }
    return desk_viewport_scroll(&app->viewport, 0, delta);
}

int viewer_coordinate(viewer *app, float value) {
    double n = floor((double)value / app->host.coordinate_scale);
    return n >= 0 && n < 8192 ? (int)n : -1;
}

static void cancel_space(viewer *app) {
    if (!app->space_target) return;
    app->space_target = 0;
    sb_view_press_button(app->view, 0);
    app->dirty = true;
}

static void cancel_press(viewer *app) {
    if (sb_view_button_label(app->view, app->pressed_target)) {
        sb_view_press_button(app->view, 0);
        app->dirty = true;
    }
    app->field_drag = app->selecting = app->dragged = false;
    app->pressed_target = 0;
}

static void copy_selection(viewer *app) {
    size_t length = 0;
    const char *text = sb_view_selection(app->view, &length);
    if (!text || !length) return;
    char *copy = malloc(length + 1);
    if (!copy) {
        fprintf(stderr, "Could not allocate clipboard text\n");
        return;
    }
    memcpy(copy, text, length);
    copy[length] = 0;
    if (!SDL_SetClipboardText(copy)) fprintf(stderr, "Copy failed: %s\n", SDL_GetError());
    free(copy);
}

static void reveal_match(viewer *app) {
    int y = sb_view_selection_y(app->view);
    int height = app->viewport.clip.h;
    int offset = app->viewport.vertical.offset;
    if (y >= 0 && (y < offset || (int64_t)y + 27 > (int64_t)offset + height))
        desk_scrollbar_set(&app->viewport.vertical, y - height / 4);
}

static void update_title(viewer *app) {
    const char *title = sb_view_title(app->view);
    if (!*title) title = app->site ? sb_site_path(app->site) : "srvrBrowser";
    int zoom = sb_view_zoom(app->view);
    if (zoom == 100 || app->site) {
        SDL_SetWindowTitle(app->window, title);
        return;
    }
    size_t capacity = strlen(title) + 16;
    char *label = malloc(capacity);
    if (label) {
        snprintf(label, capacity, "%s (%d%%)", title, zoom);
        SDL_SetWindowTitle(app->window, label);
        free(label);
    }
}

static void find_text(viewer *app, bool reverse, bool restart);

static void refresh_match(viewer *app) {
    /* Responsive rules can remove a match or reveal a previously hidden one. */
    if (app->find.text.length && sb_view_selection_y(app->view) < 0)
        find_text(app, false, true);
    else
        reveal_match(app);
}

static void zoom_page(viewer *app, int direction) {
    static const int levels[] = {50, 67, 75, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300};
    int old = sb_view_zoom(app->view), desired = direction ? old : 100;
    for (size_t i = 0; i < sizeof(levels) / sizeof(levels[0]); ++i) {
        if (direction > 0 && levels[i] > old) { desired = levels[i]; break; }
        if (direction < 0 && levels[i] < old) desired = levels[i];
    }
    if (old == desired) return;
    sb_scroll_position anchor = sb_view_capture_scroll(app->view, app->viewport.vertical.offset);
    if (sb_view_set_zoom(app->view, desired)) {
        fprintf(stderr, "Cannot zoom: %s\n", sb_view_error(app->view));
        return;
    }
    cancel_press(app);
    desk_viewport_configure(&app->viewport, app->page.frame, app->page.frame.w,
                            sb_view_height(app->view), 0);
    desk_scrollbar_set(&app->viewport.vertical, sb_view_restore_scroll(app->view, anchor));
    if (app->finding) refresh_match(app);
    app->reveal_field = true;
    update_title(app);
    app->dirty = true;
}

static void find_text(viewer *app, bool reverse, bool restart) {
    if (restart) sb_view_select(app->view, 0, 0);
    int flags = (reverse ? SB_FIND_REVERSE : 0) |
                (app->find.match_case.checked ? SB_FIND_MATCH_CASE : 0);
    app->no_match = false;
    if (app->find.text.length) {
        if (!sb_view_find(app->view, app->find.text.data, flags)) app->no_match = true;
        else reveal_match(app);
    }
    app->dirty = true;
}

/* Only the focused UI receives editing and clipboard commands. The SDL
 * adapter continues to own the window, its canvas and text composition. */
static int set_finding(viewer *app, bool open) {
    cancel_press(app);
    app->form_notice[0] = 0;
    app->finding = open;
    if (open && app->editing) {
        sb_view_focus(app->view, 0);
        if (viewer_field_sync(app)) return -1;
    }
    app->host.ui = open ? &app->find.ui : &app->ui;
    if (open) {
        if (desk_searchbar_open(&app->find, NULL)) return -1;
        if (app->hand) SDL_SetCursor(SDL_GetDefaultCursor());
    } else {
        desk_searchbar_focus(&app->find, 0);
    }
    if (resize(app)) return -1;
    if (open) find_text(app, false, true);
    return 0;
}

static void draw_find(viewer *app) {
    struct desk_canvas *canvas = &app->host.canvas;
    const struct desk_theme *theme = &desk_theme_silver;
    int y = canvas->height - FIND_HEIGHT;
    desk_fill(canvas, (struct desk_rect){0, y, canvas->width, FIND_HEIGHT}, theme->surface);
    desk_fill(canvas, (struct desk_rect){0, y, canvas->width, 1}, theme->border);
    if (app->find.frame.x >= 100)
        desk_label_draw(canvas, (struct desk_rect){10, y + 12, 88, 24}, theme->body,
                        app->no_match ? "No match" : "Find", app->no_match ? 0x94351c : theme->text);
    desk_searchbar_draw(canvas, &app->find, theme);
#ifdef SB_CORETEXT
    int drawn = viewer_draw_native_query(app);
    if (drawn < 0) app->paint_error = -1;
    if (drawn) return;
#endif
    srvrui_sdl3_draw_preedit(&app->host, theme);
}

static int find_event(viewer *app, const SDL_Event *event, struct desk_action action) {
    bool key = app->find.ui.active && event->type == SDL_EVENT_KEY_DOWN &&
               event->key.windowID == SDL_GetWindowID(app->window) && !app->host.composing;
    bool prev = key && (event->key.mod & SDL_KMOD_SHIFT);
    bool shortcut = key && (event->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI));
    if ((key && event->key.scancode == SDL_SCANCODE_ESCAPE) ||
        (action.id == DESK_SEARCH_CLOSE && (action.flags & DESK_WIDGET_ACTIVATED)))
        return set_finding(app, false);
    if (shortcut && event->key.scancode == SDL_SCANCODE_F)
        return set_finding(app, true);
    if ((action.flags & DESK_WIDGET_CHANGED) &&
        (action.id == DESK_SEARCH_QUERY_FIELD || action.id == DESK_SEARCH_CASE))
        find_text(app, false, true);
    else if ((action.flags & DESK_EDIT_SUBMIT) ||
             (key && event->key.scancode == SDL_SCANCODE_F3) ||
             (shortcut && event->key.scancode == SDL_SCANCODE_G))
        find_text(app, prev, false);
    else if ((action.flags & DESK_WIDGET_ACTIVATED) &&
             (action.id == DESK_SEARCH_NEXT || action.id == DESK_SEARCH_PREVIOUS))
        find_text(app, action.id == DESK_SEARCH_PREVIOUS, false);
    else if (key && (event->key.scancode == SDL_SCANCODE_PAGEUP ||
                     event->key.scancode == SDL_SCANCODE_PAGEDOWN))
        action.flags |= scroll_key(app, &event->key);
    if (action.flags & SRVRUI_SDL3_LAYOUT) refresh_match(app);
    if (action.flags & (DESK_WIDGET_REDRAW | DESK_UI_SCROLLED)) app->dirty = true;
    return 0;
}

static size_t target_at(viewer *app, float x, float y) {
    int px = viewer_coordinate(app, x), py = viewer_coordinate(app, y);
    return sb_srvrui_target_at(app->view, app->page.frame, app->viewport.vertical.offset,
                             (int)px, (int)py);
}

static void finish_navigation(viewer *app, int status) {
    viewer_picker_cancel(app);
    cancel_space(app);
    app->dirty = true;
    cancel_press(app);
#ifdef SB_LOOPBACK
    if (app->transport) {
        app->loading = status == 1;
        app->retry = status < 0 && app->last_action != SEND_FORM;
        if (app->loading) return;
        if (!status) app->last_action = RELOAD;
    } else
#endif
        status = load_site(app, status);
    if (status) {
        fprintf(stderr, "%s\n", sb_site_message(app->site));
        return;
    }
    update_title(app);
    configure_bar(app);
    desk_viewport_configure(&app->viewport, app->page.frame, app->page.frame.w,
                            sb_view_height(app->view), 0);
    desk_scrollbar_set(&app->viewport.vertical, sb_site_scroll(app->site));
}

#ifdef SB_LOOPBACK
int viewer_pump(viewer *app) {
    if (!app->loading) return 0;
    int status = sb_curl_pump(app->transport);
    if (status == 1) return 0;
    /* A press begun on the previous document or Stop button must not
     * activate a different control after a commit. */
    bar_event(app, (struct desk_widget_event){.type = DESK_WIDGET_CANCEL});
    finish_navigation(app, status);
    if (!status && app->finding) find_text(app, false, true);
    return viewer_field_sync(app);
}

static void stop_load(viewer *app) {
    sb_site_cancel(app->site);
    app->loading = false;
    app->retry = app->last_action != SEND_FORM;
    cancel_space(app);
    cancel_press(app);
    app->dirty = true;
}
#endif

static void command(viewer *app, int action) {
    int scroll = app->viewport.vertical.offset;
#ifdef SB_LOOPBACK
    if (app->transport) {
        if (action == RELOAD && app->loading) {
            stop_load(app);
            return;
        }
        if (action == RELOAD && app->retry) action = app->last_action;
        if (action == OPEN_LINK) {
            finish_navigation(app, sb_site_open(app->site, app->last_href, scroll));
            return;
        }
        if (action != RELOAD && !sb_site_can_move(app->site, action == BACK ? -1 : 1)) return;
        app->last_action = action;
    }
#endif
    if (action == RELOAD) finish_navigation(app, sb_site_reload(app->site, scroll));
    else {
        int dir = action == BACK ? -1 : 1;
        if (sb_site_can_move(app->site, dir))
            finish_navigation(app, sb_site_history(app->site, dir, scroll));
    }
}

static void reveal_target(viewer *app, size_t target);

static void handle_activation(viewer *app, size_t target, int action) {
    app->dirty = true;
    if (action == SB_INVALID_FORM) {
        size_t invalid = sb_view_focused(app->view);
        const char *message = "Invalid control unavailable";
        char hint[64];
        if (sb_view_value_too_short(app->view, invalid)) {
            int min = sb_view_field_min_length(app->view, invalid);
            snprintf(hint, sizeof hint, "Use at least %d characters", min);
            message = hint;
        } else if (sb_view_value_too_long(app->view, invalid)) {
            int max = sb_view_field_max_length(app->view, invalid);
            if (!max) message = "Leave this field empty";
            else {
                snprintf(hint, sizeof hint, "Use at most %d character%s", max, max == 1 ? "" : "s");
                message = hint;
            }
        } else if (sb_view_field_value(app->view, invalid))
            message = "Enter a value for this field";
        else if (sb_view_option_count(app->view, invalid) != SIZE_MAX)
            message = "Choose an option";
        else if (sb_view_checked(app->view, invalid) >= 0)
            message = "Check this box to continue";
        snprintf(app->form_notice, sizeof app->form_notice, "%s", message);
        if (invalid) reveal_target(app, invalid);
        return;
    }
    if (action == SB_SUBMIT_FORM) {
        size_t button = sb_view_submitter(app->view, target);
#ifdef SB_LOOPBACK
        if (app->transport) {
            int status = sb_site_submit(app->site, button, app->viewport.vertical.offset);
            /* A refused action never reached the provider. For an issued
             * POST, retain only the action kind until its receipt arrives. */
            app->last_action = status == 1 ? SEND_FORM : RELOAD;
            finish_navigation(app, status);
            app->retry = false;
            return;
        }
#endif
        sb_form_data data;
        if (sb_view_encode_form(app->view, button, &data, NULL, 0))
            snprintf(app->form_notice, sizeof app->form_notice, "Unsupported form");
        else
            snprintf(app->form_notice, sizeof app->form_notice, "Offline preview  %s  %zu bytes",
                     data.post ? "POST" : "GET", data.length);
        return;
    }
    if (action == SB_OPEN_PICKER) {
        viewer_picker_open(app);
        return;
    }
    if (action != SB_FOLLOW_LINK) return;
    const char *href = sb_view_link_href(app->view, target);
    if (!href) return;
    if (app->site) {
        int status = sb_site_open(app->site, href, app->viewport.vertical.offset);
#ifdef SB_LOOPBACK
        if (app->transport) {
            app->last_action = status == 1 ? OPEN_LINK : RELOAD;
            if (status == 1) snprintf(app->last_href, sizeof app->last_href, "%s", href);
        }
#endif
        finish_navigation(app, status);
        if (status < 0) app->retry = false; /* a denied link was never dispatched */
        return;
    }
    int y = sb_view_fragment_y(app->view, href);
    if (y < 0) return;
    desk_scrollbar_set(&app->viewport.vertical, y);
    app->dirty = true;
}

static void activate(viewer *app, size_t target) {
    if (app->loading && sb_view_submitter(app->view, target)) return;
    handle_activation(app, target, sb_view_activate(app->view, target));
}

static void reveal_target(viewer *app, size_t target) {
    int y = sb_view_focus_y(app->view, target);
    int offset = app->viewport.vertical.offset;
    int left, top, width, height;
    if (sb_view_link_href(app->view, target) ||
        sb_view_control_box(app->view, target, &left, &top, &width, &height)) height = 27;
    if (y >= 0 && (y < offset || (int64_t)y + height > (int64_t)offset + app->viewport.clip.h))
        desk_scrollbar_set(&app->viewport.vertical, y - app->viewport.clip.h / 4);
    app->dirty = true;
}

static void focus_next(viewer *app, bool reverse) {
    cancel_space(app);
    reveal_target(app, sb_view_focus_next(app->view, reverse));
}

static bool bar_event(viewer *app, struct desk_widget_event event) {
    if (!app->site) return false;
    bool handled = false;
    for (int i = BACK; i <= RELOAD; ++i) {
        struct desk_button *button = &app->navigation[i];
        if (button->armed || desk_widget_contains(button->frame, event.x, event.y)) handled = true;
        unsigned flags = desk_button_event(button, event);
        if (flags & DESK_WIDGET_REDRAW) app->dirty = true;
        if (flags & DESK_WIDGET_ACTIVATED) {
            command(app, i);
            return true;
        }
    }
    return handled;
}

static size_t caret_at(viewer *app, int x, int y) {
    struct desk_rect r = app->page.frame;
    int64_t doc_y = (int64_t)y - r.y + app->viewport.vertical.offset;
    return sb_view_caret_at(app->view, x - r.x, doc_y > INT32_MAX ? INT32_MAX : (int)doc_y);
}

static void drag_selection(viewer *app, int x, int y) {
    if (sb_view_button_label(app->view, app->pressed_target)) {
        size_t hover = sb_srvrui_target_at(app->view, app->page.frame, app->viewport.vertical.offset, x, y);
        sb_view_press_button(app->view, hover == app->pressed_target ? hover : 0);
        app->dirty = true;
        return;
    }
    if (app->field_drag) {
        sb_view_field_point(app->view, app->editing, x - app->page.frame.x, 1);
        app->dirty = true;
        if (abs(x - app->press_x) >= 3) app->pressed_target = 0;
        return;
    }
    if (!app->selecting && !app->pressed_target) return;
    if (!app->dragged && abs(x - app->press_x) < 3 && abs(y - app->press_y) < 3) return;
    app->dragged = true;
    app->pressed_target = 0;
    if (!app->selecting) return;
    sb_view_focus(app->view, 0);
    size_t end = caret_at(app, x, y);
    if (end != SIZE_MAX && !sb_view_select(app->view, app->selection_start, end))
        app->dirty = true;
}

static void pointer(viewer *app, const SDL_MouseButtonEvent *e) {
    if (e->windowID != SDL_GetWindowID(app->window) || e->button != SDL_BUTTON_LEFT) return;
    bool down = e->type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    cancel_space(app);
    struct desk_widget_event press = {.type = DESK_WIDGET_POINTER, .down = down, .pressed = down,
        .x = viewer_coordinate(app, e->x),
        .y = viewer_coordinate(app, e->y)};
    if (bar_event(app, press)) {
        cancel_press(app);
        return;
    }
    size_t target = target_at(app, e->x, e->y);
    if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        cancel_press(app);
        if (!desk_widget_contains(app->page.frame, press.x, press.y)) return;
        app->press_x = press.x;
        app->press_y = press.y;
        if (sb_view_field_value(app->view, target)) {
            sb_view_select(app->view, 0, 0);
            if (sb_view_field_point(app->view, target, press.x - app->page.frame.x, 0)) return;
            app->pressed_target = target;
            app->field_drag = app->dirty = true;
            return;
        }
        app->selection_start = caret_at(app, press.x, press.y);
        bool button = sb_view_button_label(app->view, target) != NULL;
        bool control = button || sb_view_checked(app->view, target) >= 0 ||
                       sb_view_option_count(app->view, target) != SIZE_MAX;
        app->selecting = app->selection_start != SIZE_MAX && !control;
        sb_view_select(app->view, 0, 0);
        app->pressed_target = target;
        /* Labels forward focus only after their own click is accepted. */
        if (!target || sb_view_link_href(app->view, target) || control)
            sb_view_focus(app->view, target);
        if (button) sb_view_press_button(app->view, target);
        app->dirty = true;
    } else {
        if (target && target == app->pressed_target) activate(app, target);
        cancel_press(app);
    }
}

static int dispatch(viewer *app, const SDL_Event *event) {
    if (viewer_picker_event(app, event)) return 0;
    if (viewer_field_event(app, event)) return 0;
    if (event->type == SDL_EVENT_KEY_DOWN && event->key.windowID == SDL_GetWindowID(app->window) &&
        event->key.scancode != SDL_SCANCODE_SPACE) cancel_space(app);
    if (event->type == SDL_EVENT_KEY_DOWN && app->host.ui->active &&
        event->key.windowID == SDL_GetWindowID(app->window) &&
        (event->key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL))) {
        switch (event->key.scancode) {
            case SDL_SCANCODE_EQUALS: case SDL_SCANCODE_KP_PLUS: zoom_page(app, 1); return 0;
            case SDL_SCANCODE_MINUS: case SDL_SCANCODE_KP_MINUS: zoom_page(app, -1); return 0;
            case SDL_SCANCODE_0: case SDL_SCANCODE_KP_0: zoom_page(app, 0); return 0;
            default: break;
        }
    }
    if (app->finding && event->type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
        event->button.windowID == SDL_GetWindowID(app->window) &&
        event->button.button == SDL_BUTTON_LEFT &&
        viewer_coordinate(app, event->button.y) < app->host.canvas.height - FIND_HEIGHT) {
        if (set_finding(app, false)) return -1;
    }
    bool wheel = app->finding && event->type == SDL_EVENT_MOUSE_WHEEL;
    if (wheel) app->find.ui.viewport = &app->viewport;
    struct desk_action action = srvrui_sdl3_event(&app->host, event);
    if (wheel) app->find.ui.viewport = NULL;
    unsigned flags = action.flags;
    if (flags & SRVRUI_SDL3_ERROR) return -1;
    if (flags & SRVRUI_SDL3_QUIT) app->quit = true;
    if (flags & SRVRUI_SDL3_LAYOUT) {
        viewer_cancel_preedit(app);
        if (resize(app)) return -1;
    }
    if (app->finding) {
        desk_ui_window_focus(&app->ui, app->find.ui.active);
#ifdef SB_CORETEXT
        viewer_hit_native_query(app, event);
#endif
        return find_event(app, event, action);
    }
    if (!app->ui.active || (flags & SRVRUI_SDL3_LAYOUT) ||
        event->type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
        cancel_space(app);
        cancel_press(app);
        bar_event(app, (struct desk_widget_event){.type = DESK_WIDGET_CANCEL});
        if (app->hand) SDL_SetCursor(SDL_GetDefaultCursor());
    } else if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
               event->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        pointer(app, &event->button);
    } else if (event->type == SDL_EVENT_MOUSE_MOTION &&
               event->motion.windowID == SDL_GetWindowID(app->window)) {
        if (app->host.down && (app->selecting || app->field_drag || app->pressed_target))
            drag_selection(app, viewer_coordinate(app, event->motion.x), viewer_coordinate(app, event->motion.y));
        else if (app->host.down)
            bar_event(app, (struct desk_widget_event){.type = DESK_WIDGET_POINTER, .down = 1,
                .x = viewer_coordinate(app, event->motion.x),
                .y = viewer_coordinate(app, event->motion.y)});
        else cancel_press(app);
        size_t hover = target_at(app, event->motion.x, event->motion.y);
        if (app->ibeam && sb_view_field_value(app->view, hover)) SDL_SetCursor(app->ibeam);
        else if (app->hand) SDL_SetCursor(hover ? app->hand : SDL_GetDefaultCursor());
    } else if (event->type == SDL_EVENT_KEY_UP && event->key.scancode == SDL_SCANCODE_SPACE &&
               event->key.windowID == SDL_GetWindowID(app->window)) {
        size_t target = app->space_target;
        cancel_space(app);
        if (target && sb_view_focused(app->view) == target) activate(app, target);
    } else if (event->type == SDL_EVENT_KEY_DOWN &&
               event->key.windowID == SDL_GetWindowID(app->window)) {
        SDL_Scancode code = event->key.scancode;
        bool modifier = (event->key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)) != 0;
        size_t focused = sb_view_focused(app->view);
        if (!modifier && sb_view_option_count(app->view, focused) != SIZE_MAX &&
            (code == SDL_SCANCODE_SPACE || code == SDL_SCANCODE_RETURN ||
             code == SDL_SCANCODE_KP_ENTER ||
             (code == SDL_SCANCODE_DOWN && (event->key.mod & SDL_KMOD_ALT)))) {
            if (!event->key.repeat && !app->host.down) activate(app, focused);
        } else if (!(event->key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL | SDL_KMOD_ALT)) &&
                   (code == SDL_SCANCODE_DOWN || code == SDL_SCANCODE_UP ||
                    code == SDL_SCANCODE_HOME || code == SDL_SCANCODE_END) &&
                   viewer_picker_step(app, code)) {
            reveal_target(app, focused);
            return 0;
        } else if (!modifier && code == SDL_SCANCODE_SPACE &&
                   (sb_view_checked(app->view, focused) >= 0 || sb_view_button_label(app->view, focused))) {
            if (!event->key.repeat && !app->host.down) {
                app->space_target = focused;
                if (sb_view_button_label(app->view, focused)) {
                    sb_view_press_button(app->view, focused);
                    app->dirty = true;
                }
            }
        } else if (modifier && code == SDL_SCANCODE_F)
            return set_finding(app, true);
        else if (code == SDL_SCANCODE_F3 || (modifier && code == SDL_SCANCODE_G)) {
            if (!app->find.text.length) return set_finding(app, true);
            find_text(app, (event->key.mod & SDL_KMOD_SHIFT) != 0, false);
        } else if (modifier && code == SDL_SCANCODE_A) {
            sb_view_select(app->view, 0, strlen(sb_view_text(app->view)));
            app->dirty = true;
        } else if (modifier && code == SDL_SCANCODE_C)
            copy_selection(app);
        else if (code == SDL_SCANCODE_ESCAPE) {
#ifdef SB_LOOPBACK
            if (app->loading) { stop_load(app); return 0; }
#endif
            sb_view_select(app->view, 0, 0);
            cancel_press(app);
            app->dirty = true;
        } else if (app->site && ((modifier && code == SDL_SCANCODE_R) || code == SDL_SCANCODE_F5))
            command(app, RELOAD);
        else if (app->site && ((modifier && code == SDL_SCANCODE_LEFTBRACKET) ||
                 ((event->key.mod & SDL_KMOD_ALT) && code == SDL_SCANCODE_LEFT)))
            command(app, BACK);
        else if (app->site && ((modifier && code == SDL_SCANCODE_RIGHTBRACKET) ||
                 ((event->key.mod & SDL_KMOD_ALT) && code == SDL_SCANCODE_RIGHT)))
            command(app, FORWARD);
        else if (code == SDL_SCANCODE_TAB)
            focus_next(app, (event->key.mod & SDL_KMOD_SHIFT) != 0);
        else if (code == SDL_SCANCODE_RETURN || code == SDL_SCANCODE_KP_ENTER) {
            if (!event->key.repeat && !modifier && !app->host.down) {
                size_t button = app->editing ? sb_view_default_button(app->view, focused)
                                             : sb_view_submitter(app->view, focused);
                if (button) activate(app, button);
                else if (sb_view_focused_link(app->view)) activate(app, focused);
            }
        } else flags |= scroll_key(app, &event->key);
    }
    if (flags & (DESK_WIDGET_REDRAW | DESK_UI_SCROLLED)) app->dirty = true;
    return 0;
}

int viewer_refresh_page(viewer *app) {
    int offset = app->viewport.vertical.offset;
    if (page_frame(app)) return -1;
    desk_scrollbar_set(&app->viewport.vertical, offset);
    if (app->picker.opened) {
        viewer_picker_cancel(app);
        viewer_picker_open(app);
    }
    if (app->form_notice[0] && sb_view_focused(app->view))
        reveal_target(app, sb_view_focused(app->view));
    return 0;
}

static int sync_notice(viewer *app, bool notice) {
    if (notice != (app->form_notice[0] != 0)) return viewer_refresh_page(app);
    return 0;
}

int viewer_ax_action(viewer *app, sb_ax_handle handle, unsigned action,
                     const char *text, size_t option) {
    sb_ax_node node;
    if (!app || app->quit || !app->ui.active || app->finding || !action ||
        (action & (action - 1)) || sb_view_ax_get(app->view, handle, &node) ||
        !(node.actions & action) || (action == SB_AX_EDIT && !text) ||
        (action == SB_AX_CHOOSE && sb_view_option_disabled(app->view, handle.node, option)) ||
        (action == SB_AX_PRESS && app->loading && node.role == SB_AX_BUTTON))
        return -1;
    if (sb_view_ax_focus(app->view, handle)) return -1;
    cancel_space(app);
    cancel_press(app);
    viewer_picker_cancel(app);
    viewer_cancel_preedit(app);
    bool notice = app->form_notice[0] != 0;
    app->form_notice[0] = 0;
    reveal_target(app, handle.node);
    int result = 0;
    if (action == SB_AX_PRESS) {
        int response = sb_view_ax_activate(app->view, handle);
        if (response < 0) result = -1;
        else handle_activation(app, handle.node, response);
    } else if (action == SB_AX_EDIT) {
        result = sb_view_ax_set_text(app->view, handle, text);
        app->reveal_field = true;
    } else if (action == SB_AX_CHOOSE)
        result = sb_view_ax_choose(app->view, handle, option);
    if (sync_notice(app, notice) || viewer_field_sync(app)) return -1;
    return result;
}

int viewer_dispatch(viewer *app, const SDL_Event *event) {
    bool notice = app->form_notice[0] != 0;
    SDL_WindowID id = SDL_GetWindowID(app->window);
    /* Changing the viewport between pointer down and up can move the
     * intended target when scrolled to the bottom of the page. */
    if (notice && ((event->type == SDL_EVENT_KEY_DOWN && event->key.windowID == id && !event->key.repeat &&
                    event->key.scancode != SDL_SCANCODE_END && event->key.scancode != SDL_SCANCODE_HOME &&
                    event->key.scancode != SDL_SCANCODE_PAGEUP && event->key.scancode != SDL_SCANCODE_PAGEDOWN) ||
                   (event->type == SDL_EVENT_MOUSE_BUTTON_UP && event->button.windowID == id) ||
                   (event->type == SDL_EVENT_TEXT_INPUT && event->text.windowID == id)))
        app->form_notice[0] = 0;
    if (dispatch(app, event)) return -1;
    if (sync_notice(app, notice)) return -1;
    if (!app->dirty && !app->quit && event->type == SDL_EVENT_MOUSE_MOTION) return 0;
    return viewer_field_sync(app);
}

int viewer_present(viewer *app) {
    if (!app->dirty || app->quit) return 0;
    if (app->site) draw_bar(app);
    desk_graphics_draw(&app->host.canvas, &app->page);
    if (app->finding) draw_find(app);
    else if (app->form_notice[0]) {
        struct desk_canvas *c = &app->host.canvas;
        int y = c->height - NOTICE_HEIGHT;
        desk_fill(c, (struct desk_rect){0, y, c->width, NOTICE_HEIGHT}, 0x183a3c);
        int height = desk_theme_silver.body->line_height;
        y += (NOTICE_HEIGHT - height) / 2;
        desk_label_ellipsis(c, (struct desk_rect){12, y, c->width - 60, height},
                            desk_theme_silver.body, app->form_notice, 0xffffff);
        desk_label_draw(c, (struct desk_rect){c->width - 38, y, 34, height},
                        desk_theme_silver.body, "Esc", 0xd9e8db);
    }
    if (app->picker.opened) {
#ifdef SB_CORETEXT
        if (viewer_draw_native_picker(app)) app->paint_error = -1;
#else
        desk_popup_draw(&app->host.canvas, &app->picker, &desk_theme_silver);
#endif
    }
    if (app->paint_error) {
        SDL_SetError("Cannot paint browser view");
        return -1;
    }
    if (srvrui_sdl3_present(&app->host)) return -1;
    app->dirty = false;
#ifdef SB_APPKIT
    if (app->mac_window) viewer_mac_refresh(app);
#endif
    return 0;
}

void viewer_close(viewer *app) {
#ifdef SB_APPKIT
    if (app->mac_window) viewer_mac_detach(app);
#endif
    if (app->field_input) SDL_StopTextInput(app->window);
    if (app->hand || app->ibeam) SDL_SetCursor(SDL_GetDefaultCursor());
    if (app->hand) SDL_DestroyCursor(app->hand);
    if (app->ibeam) SDL_DestroyCursor(app->ibeam);
    srvrui_sdl3_destroy(&app->host);
    if (app->window) SDL_DestroyWindow(app->window);
#ifdef SB_APPKIT
    if (app->mac_window) viewer_mac_close(app);
#endif
    SDL_Quit();
#ifdef SB_LOOPBACK
    sb_curl_destroy(app->transport);
    if (app->curl_initialized) curl_global_cleanup();
#endif
    sb_site_destroy(app->site);
    local_close_root(app->root_fd);
    sb_view_destroy(app->view);
    *app = (viewer){.root_fd = -1};
}
