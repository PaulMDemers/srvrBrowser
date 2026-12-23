#include "window.h"
#include "input.h"
#include "wire.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A wake is just a hint. The queue owns the result, including when a filter
 * drops an event or an old notification arrives after a newer submission. */
static void wake(void *context) {
    const render_window *app = context;
    if (app->wake_event && SDL_EventEnabled(app->wake_event)) {
        SDL_Event event = {.user = {.type = app->wake_event, .windowID = app->window_id}};
        (void)SDL_PushEvent(&event);
    }
}

static uint32_t viewport_height(const render_window *app) {
    int height = app->host.canvas.height - RENDER_BAR_HEIGHT;
    return height > 0 ? (uint32_t)height : 0;
}

static uint32_t limit(const render_window *app, uint32_t document_height) {
    uint32_t height = viewport_height(app);
    uint32_t end = document_height > height ? document_height - height : 0;
    return end < WIRE_MAX_SCROLL ? end : WIRE_MAX_SCROLL;
}

static void update(render_window *app, bool loading, int status) {
    /* A press on Stop must never release on a new action after completion. */
    if (app->loading != loading) desk_ui_layout_changed(&app->ui);
    app->loading = loading;
    app->status = status;
    app->ui.controls[0].label = loading ? "Stop" : status != RENDER_OK ? "Retry" :
                                app->path ? "Reload" : "Redraw";
    app->dirty = true;
}

static void discard_candidate(render_window *app) {
    free(app->candidate.bytes);
    app->candidate = (render_source){0};
    app->reloading = false;
}

static void submit_reload(render_window *app) {
    if (!++app->id) ++app->id;
    app->reloading = true;
    app->scrolling = false;
    app->correcting = false;
    app->scroll = app->frame.scroll;
    app->wheel = 0;
    uint32_t width = app->host.canvas.width, height = viewport_height(app);
    int status = app->candidate.bytes
        ? render_queue_submit(app->queue, app->candidate.bytes, app->candidate.length,
                              app->id, width, height, 0)
        : render_queue_submit_file(app->queue, app->path, app->id, width, height);
    if (status != RENDER_OK) {
        render_queue_cancel(app->queue);
        discard_candidate(app);
    }
    update(app, status == RENDER_OK, status);
}

static void request(render_window *app, uint32_t scroll, bool correcting) {
    if (!++app->id) ++app->id;
    app->scroll = scroll;
    app->correcting = correcting;
    app->scrolling = false;
    int status = render_queue_submit(app->queue, app->html, app->length, app->id,
                                     app->host.canvas.width, viewport_height(app), scroll);
    if (status != RENDER_OK) render_queue_cancel(app->queue);
    update(app, status == RENDER_OK, status);
}

static void retry(render_window *app) {
    if (app->path) {
        discard_candidate(app);
        submit_reload(app);
    } else request(app, app->scroll, false);
}

/* Hold the old document and frame until the replacement can be presented at
 * this window size. Resizing during a read never opens the file a second time. */
static void finish_reload(render_window *app, int status, render_frame frame, render_source source) {
    if (source.bytes) app->candidate = source;
    if (status == RENDER_OK && !app->candidate.bytes) status = RENDER_FAILED;
    if (status != RENDER_OK) {
        render_frame_dispose(&frame);
        discard_candidate(app);
        update(app, false, status);
        return;
    }
    if (frame.width != (uint32_t)app->host.canvas.width || frame.height != viewport_height(app)) {
        render_frame_dispose(&frame);
        submit_reload(app);
        return;
    }
    free(app->owned);
    app->owned = app->candidate.bytes;
    app->html = app->owned;
    app->length = app->candidate.length;
    app->candidate = (render_source){0};
    app->reloading = false;
    app->scroll = 0;
    app->wheel = 0;
    render_frame_dispose(&app->frame);
    app->frame = frame;
    update(app, false, RENDER_OK);
}

static void receive(render_window *app) {
    render_frame frame = {0};
    render_source source = {0};
    uint32_t id;
    int status;
    if (!app->loading ||
        !render_queue_take_source(app->queue, &id, &status, &frame, &source)) return;
    if (id != app->id) {
        free(source.bytes);
        render_frame_dispose(&frame);
        return;
    }
    if (app->reloading) {
        finish_reload(app, status, frame, source);
        return;
    }
    if (status == RENDER_OK) {
        /* A wider layout can shorten the document. Never publish the empty
         * tail, and never chase a helper that keeps changing the height. */
        uint32_t end = limit(app, frame.document_height);
        if (app->scroll > end) {
            render_frame_dispose(&frame);
            if (!app->correcting) request(app, end, true);
            else update(app, false, RENDER_FAILED);
            return;
        }
        render_frame_dispose(&app->frame);
        app->frame = frame;
        if (app->scrolling && app->scroll != frame.scroll) {
            request(app, app->scroll, false);
            app->scrolling = app->loading;
            return;
        }
    }
    update(app, false, status);
}

static void stop(render_window *app) {
    if (!app->loading) return;
    render_queue_cancel(app->queue);
    discard_candidate(app);
    app->scroll = app->frame.scroll;
    update(app, false, RENDER_CANCELLED);
}

static void move_to(render_window *app, int64_t position) {
    if (!app->frame.pixels || app->reloading) return;
    uint32_t end = limit(app, app->frame.document_height);
    uint32_t offset = position < 0 ? 0 : position > end ? end : (uint32_t)position;
    if (offset == app->scroll) return;
    /* Restarting the child at trackpad frequency can starve every frame.
     * Keep one job making progress toward the target, and collapse further
     * movement into a single offset. A reversal supersedes immediately. */
    if (app->loading && app->scrolling &&
        ((app->frame.scroll < app->scroll && app->scroll < offset) ||
         (app->frame.scroll > app->scroll && app->scroll > offset))) {
        app->scroll = offset;
        return;
    }
    request(app, offset, false);
    app->scrolling = app->loading;
}

static void resize(render_window *app) {
    struct desk_rect button = {app->host.canvas.width - 94, 7, 82, 30};
    desk_button_configure(&app->button, button, 1);
    desk_button_centered(&app->button, 1);
    desk_ui_layout_changed(&app->ui);
    app->wheel = 0;
    if (!app->reloading) request(app, app->scroll, false);
}

static const char *message(const render_window *app) {
    if (app->reloading) return "Reloading...";
    if (app->loading) return app->scrolling ? "Scrolling..." : "Rendering...";
    switch (app->status) {
    case RENDER_OK: return app->host.canvas.width < 400 ? "Read only" : "Read-only preview";
    case RENDER_TIMEOUT: return "Renderer timed out";
    case RENDER_BUSY: return "Renderer busy";
    case RENDER_REJECTED: return "Page rejected";
    case RENDER_FILE_ERROR: return "Can't read file";
    case RENDER_CANCELLED: return "Rendering stopped";
    case RENDER_INVALID: return "Invalid request";
    default: return "Renderer failed";
    }
}

static bool present(render_window *app) {
    struct desk_canvas *c = &app->host.canvas;
    const struct desk_theme *t = &desk_theme_silver;
    render_frame *frame = &app->frame;
    int w = c->width, h = viewport_height(app);
    /* Keep the last successful page at its original scale during a resize. */
    desk_fill(c, (struct desk_rect){0, RENDER_BAR_HEIGHT, w, h}, 0xffffff);
    if (frame->pixels) {
        size_t width = frame->width < (uint32_t)w ? frame->width : (uint32_t)w;
        for (int y = 0; y < h && (uint32_t)y < frame->height; ++y)
            memcpy(c->pixels + (RENDER_BAR_HEIGHT + y) * c->stride,
                   frame->pixels + y * frame->width, width * sizeof(uint32_t));
    }
    desk_fill(c, (struct desk_rect){0, 0, w, RENDER_BAR_HEIGHT}, t->surface);
    desk_fill(c, (struct desk_rect){0, RENDER_BAR_HEIGHT - 1, w, 1}, t->border);
    int line = t->body->line_height, y = (RENDER_BAR_HEIGHT - line) / 2;
    int right = app->button.frame.x - 12;
    const char *label = message(app);
    bool error = app->status != RENDER_OK && app->status != RENDER_CANCELLED;
    const char *detail = "";
    char position[32];
    if (!frame->pixels && !app->loading) {
        const char *hint = "Press R to try again";
        int left = (w - desk_text_width(t->body, hint)) / 2;
        desk_text(c, t->body, left, RENDER_BAR_HEIGHT + (h - line) / 2, hint, t->muted);
    }
    if (frame->pixels && ((app->loading && !app->scrolling) || app->status != RENDER_OK))
        detail = "Showing last preview";
    else if (frame->pixels && limit(app, frame->document_height)) {
        unsigned percent = (unsigned)(100ull * frame->scroll / limit(app, frame->document_height));
        snprintf(position, sizeof position, "%u%%", percent);
        detail = position;
    }
    int x = right - desk_text_width(t->body, detail);
    if (x > 42 + desk_text_width(t->body, label))
        desk_text(c, t->body, x, y, detail, t->muted);
    desk_label_ellipsis(c, (struct desk_rect){14, y, right - 14, line},
                        t->body, label, error ? 0x942c25 : t->text);
    desk_ui_draw(c, &app->ui, t);
    if (srvrui_sdl3_present(&app->host)) {
        app->failed = true;
        return false;
    }
    app->dirty = false;
    return true;
}

bool render_window_open(render_window *app, const char *helper, const void *html,
                        size_t length, int timeout_ms) {
    *app = (render_window){.html = html, .length = length};
    if (!html || !length || length > WIRE_MAX_INPUT) return SDL_SetError("Invalid HTML input");
    const char *title = helper ? "Srvr Browser - Renderer Preview" : "Srvr Browser - XPC Preview";
    app->window = SDL_CreateWindow(title, 800, 600,
                                   SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!app->window || !SDL_SetWindowMinimumSize(app->window, 320, 160) ||
        !SDL_SetWindowMaximumSize(app->window, WIRE_MAX_WIDTH, WIRE_MAX_HEIGHT)) return false;
    desk_ui_init(&app->ui);
    if (desk_ui_add(&app->ui, 1, DESK_CONTROL_BUTTON, &app->button, "Stop") ||
        srvrui_sdl3_init(&app->host, app->window, &app->ui)) return false;
    app->window_id = SDL_GetWindowID(app->window);
    app->wake_event = SDL_RegisterEvents(1);
    app->queue = render_queue_create(helper, timeout_ms, wake, app);
    if (!app->queue) return SDL_SetError("Cannot start render queue");
    resize(app);
    return present(app);
}

bool render_window_open_file(render_window *app, const char *helper, const char *path,
                             unsigned char *html, size_t length, int timeout_ms) {
    char *selected = render_document_path(path);
    if (!selected) {
        *app = (render_window){.owned = html};
        return SDL_SetError("Cannot save document path");
    }
    bool ok = render_window_open(app, helper, html, length, timeout_ms);
    app->path = selected;
    app->owned = html;
    return ok;
}

bool render_window_dispatch(render_window *app, const SDL_Event *event) {
    int width = app->host.canvas.width, height = app->host.canvas.height;
    struct desk_action action = srvrui_sdl3_event(&app->host, event);
    if (action.flags & SRVRUI_SDL3_ERROR) app->failed = true;
    if (app->failed || (action.flags & SRVRUI_SDL3_QUIT)) return false;
    if (action.flags & DESK_WIDGET_REDRAW) app->dirty = true;
    if ((action.flags & SRVRUI_SDL3_LAYOUT) &&
        (width != app->host.canvas.width || height != app->host.canvas.height)) resize(app);
    if (action.flags & DESK_WIDGET_ACTIVATED) {
        if (app->loading) stop(app);
        else retry(app);
    }
    if (event->type == SDL_EVENT_MOUSE_WHEEL && event->wheel.windowID == app->window_id &&
        isfinite(event->wheel.y)) {
        double delta = event->wheel.y * (event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? 40.0 : -40.0);
        app->wheel += delta;
        int pixels = (int)fmax(-WIRE_MAX_SCROLL, fmin(WIRE_MAX_SCROLL, app->wheel));
        app->wheel = fmod(app->wheel, 1.0);
        move_to(app, (int64_t)app->scroll + pixels);
    }
    if (event->type == SDL_EVENT_KEY_DOWN && event->key.windowID == app->window_id) {
        int64_t offset = app->scroll;
        app->wheel = 0;
        switch (event->key.key) {
        case SDLK_ESCAPE: stop(app); break;
        case SDLK_R: if (!event->key.repeat) retry(app); break;
        case SDLK_HOME: move_to(app, 0); break;
        case SDLK_END: move_to(app, WIRE_MAX_SCROLL); break;
        case SDLK_UP: move_to(app, offset - 40); break;
        case SDLK_DOWN: move_to(app, offset + 40); break;
        case SDLK_PAGEUP: move_to(app, offset - viewport_height(app)); break;
        case SDLK_PAGEDOWN: move_to(app, offset + viewport_height(app)); break;
        }
    }
    return true;
}

bool render_window_step(render_window *app, int wait_ms) {
    if (app->failed) return false;
    if (app->dirty) wait_ms = 0;
    if (app->loading && (wait_ms < 0 || wait_ms > 50)) wait_ms = 50;
    SDL_Event event;
    if (SDL_WaitEventTimeout(&event, wait_ms)) {
        /* Bound each batch so continuous input cannot starve presentation. */
        for (int i = 0; ; ++i) {
            if (!render_window_dispatch(app, &event)) return false;
            if (i == 63 || !SDL_PollEvent(&event)) break;
        }
    }
    receive(app);
    return !app->dirty || present(app);
}

void render_window_close(render_window *app) {
    render_queue_destroy(app->queue);
    discard_candidate(app);
    free(app->owned);
    free(app->path);
    render_frame_dispose(&app->frame);
    srvrui_sdl3_destroy(&app->host);
    if (app->window) SDL_DestroyWindow(app->window);
    *app = (render_window){0};
}
