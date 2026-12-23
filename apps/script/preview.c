#include "preview.h"
#include "deferred.h"
#include "local.h"
#include <stdio.h>

/* The result belongs to this call. Only a short copy of the first error
 * in a dispatch survives to the next rendering checkpoint. */
static void report(script_preview *preview, sb_script_status status, const sb_script_result *result) {
    const char *name = sb_script_status_name(status);
    fprintf(stderr, "Script %zu at byte %zu (%s): %s\n", result->source_index + 1,
            result->offset, name, result->message ? result->message : "execution failed");
    if (!preview->diagnostic[0])
        snprintf(preview->diagnostic, sizeof preview->diagnostic, "Script %zu   %s at byte %zu",
                 result->source_index + 1, name, result->offset);
}

static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    if (event->phase != SB_AT_TARGET) return 0;
    script_preview *preview = context;
    unsigned flags = 0;
    sb_script_result result;
    sb_script_status status = sb_script_dom_dispatch_with_flags(preview->realm, view, event,
                                                               &flags, &result);
    if (status != SB_SCRIPT_OK) report(preview, status, &result);
    sb_script_result_dispose(&result);
    preview->pending = true;
    if (event->type == SB_SUBMIT && !(flags & SB_PREVENT_DEFAULT))
        preview->submitter = event->submitter;
    return flags;
}

/* Leave the viewer's byte count or unsupported-form notice in place if
 * the whole body cannot fit. Never print field contents to the terminal. */
static void show_body(viewer *app, size_t submitter) {
    sb_form_data data;
    char body[sizeof app->form_notice];
    if (sb_view_encode_form(app->view, submitter, &data, body, sizeof body)) return;
    const char *prefix = data.post ? "Offline POST   " : "Offline GET   ";
    if (data.length && SDL_strlen(prefix) + data.length < sizeof app->form_notice)
        SDL_snprintf(app->form_notice, sizeof app->form_notice, "%s%s", prefix, body);
}

static int publish(script_preview *preview) {
    if (!preview->pending) return 0;
    viewer *app = &preview->app;
    preview->pending = false;
    sb_script_status status = sb_script_dom_flush(preview->realm);
    if (status != SB_SCRIPT_OK) {
        fprintf(stderr, "Script update failed (%s)\n", sb_script_status_name(status));
        SDL_strlcpy(preview->diagnostic, "Script update failed", sizeof preview->diagnostic);
    }
    if (preview->diagnostic[0])
        SDL_strlcpy(app->form_notice, preview->diagnostic, sizeof app->form_notice);
    else if (preview->submitter)
        show_body(app, preview->submitter);
    preview->diagnostic[0] = 0;
    preview->submitter = 0;
    if (viewer_refresh_page(app)) return -1;
    return viewer_field_sync(app);
}

int preview_open(script_preview *preview, const char *root, const char *entry, unsigned density) {
    *preview = (script_preview){0};
    viewer *app = &preview->app;
    if (viewer_init_view(app)) return -1;
    int fd = local_open_root(root);
    if (fd < 0) {
        fprintf(stderr, "Cannot open local preview directory\n");
        return -1;
    }
    sb_script_result result;
    sb_script_status status = sb_script_local_load(app->view, fd, entry, VIEWER_INITIAL_WIDTH, NULL,
                                                  &preview->realm, &result);
    local_close_root(fd);
    if (status != SB_SCRIPT_OK) report(preview, status, &result);
    sb_script_result_dispose(&result);
    if (status != SB_SCRIPT_OK || viewer_open_window(app, density)) return -1;
    char title[512] = "Local script preview";
    const char *page_title = sb_view_title(app->view);
    if (*page_title) {
        size_t length = SDL_strlcat(title, " — ", sizeof title);
        SDL_utf8strlcpy(title + length, page_title, sizeof title - length);
    }
    if (!SDL_SetWindowTitle(app->window, title)) {
        fprintf(stderr, "Cannot set preview title: %s\n", SDL_GetError());
        return -1;
    }
    sb_view_set_event_handler(app->view, observe, preview);
    return 0;
}

static int advance(script_preview *preview, uint64_t now, int *wait) {
    if (sb_script_dom_clock(preview->realm, now, wait) == SB_SCRIPT_OK) return 0;
    SDL_SetError("Cannot advance script clock");
    return -1;
}

int preview_dispatch(script_preview *preview, const SDL_Event *event, uint64_t now_ms) {
    int wait;
    /* A timer scheduled by input is relative to this event, even after a
     * long idle wait. Never invoke a timer from inside the view observer. */
    if (advance(preview, now_ms, &wait) || viewer_dispatch(&preview->app, event)) return -1;
    return publish(preview);
}

int preview_tick(script_preview *preview, uint64_t now_ms, int *wait_ms) {
    if (advance(preview, now_ms, wait_ms) || publish(preview)) return -1;
    if (*wait_ms != 0) return 0;
    int fired = 0;
    sb_script_result result;
    sb_script_status status = sb_script_dom_pump(preview->realm, now_ms, &fired, &result);
    if (status != SB_SCRIPT_OK) report(preview, status, &result);
    sb_script_result_dispose(&result);
    if (!fired) {
        SDL_SetError("Could not consume due timer");
        return -1;
    }
    preview->pending = true;
    if (publish(preview)) return -1;
    return advance(preview, now_ms, wait_ms);
}

#ifdef SB_APPKIT
static int before_native_action(void *context) {
    script_preview *preview = context;
    int wait;
    /* A listener can schedule a timeout before SDL delivers the wake
     * event. Advance the clock here, outside the view's dispatch guard. */
    return advance(preview, SDL_GetTicks() - preview->origin, &wait);
}
#endif

int preview_run(script_preview *preview) {
    preview->origin = SDL_GetTicks();
#ifdef SB_APPKIT
    preview->app.mac_action_context = preview;
    preview->app.mac_before_action = before_native_action;
#endif
    while (!preview->app.quit) {
        int wait;
        uint64_t turn = SDL_GetTicks();
        if (preview_tick(preview, turn - preview->origin, &wait) || viewer_present(&preview->app)) return -1;
        /* Account for time spent in the callback and paint. Check input
         * even when another timer is already due. */
        SDL_Event event;
        if (wait < 0) {
            if (!SDL_WaitEvent(&event)) return -1;
        } else {
            uint64_t elapsed = SDL_GetTicks() - turn;
            int remaining = elapsed < (uint64_t)wait ? wait - (int)elapsed : 0;
            if (!SDL_WaitEventTimeout(&event, remaining)) continue;
        }
        if (preview_dispatch(preview, &event, SDL_GetTicks() - preview->origin)) return -1;
    }
    return 0;
}

void preview_close(script_preview *preview) {
#ifdef SB_APPKIT
    preview->app.mac_before_action = NULL;
    preview->app.mac_action_context = NULL;
#endif
    sb_view_set_event_handler(preview->app.view, NULL, NULL);
    if (preview->realm) sb_script_realm_destroy(preview->realm);
    preview->realm = NULL;
    viewer_close(&preview->app);
}
