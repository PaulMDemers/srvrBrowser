#include "viewer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The page has one text target. The SrvrUI adapter independently manages
 * the Find widget, so release the page's SDL session before opening Find. */
void viewer_cancel_preedit(viewer *app) {
    if (!app->preediting) return;
    app->preediting = false;
    sb_view_field_preedit(app->view, NULL);
    SDL_ClearComposition(app->window);
    app->dirty = true;
}

int viewer_field_sync(viewer *app) {
    size_t target = sb_view_focused(app->view);
    if (app->finding || !app->ui.active || app->quit || !sb_view_field_value(app->view, target))
        target = 0;
    bool input = target && !sb_view_field_readonly(app->view, target);
    bool reveal = app->reveal_field || target != app->editing;
    app->reveal_field = false;
    if (target != app->editing || input != app->field_input) {
        viewer_cancel_preedit(app);
        if (app->field_input && !SDL_StopTextInput(app->window)) return -1;
        app->field_input = false;
        app->editing = target;
        if (input && !SDL_StartTextInput(app->window)) return -1;
        app->field_input = input;
    }
    if (!target) return 0;
    int x, y, h;
    if (sb_view_field_cursor(app->view, &x, &y, &h)) return 0;
    struct desk_rect frame = app->page.frame;
    int offset = app->viewport.vertical.offset;
    /* Keep typing visible after reflow or a scroll, but let an ordinary
     * wheel event move away from a focused field. */
    if (reveal && (y < offset || (int64_t)y + h > (int64_t)offset + frame.h)) {
        int margin = frame.h > h ? (frame.h - h) / 2 : 0;
        desk_scrollbar_set(&app->viewport.vertical, y > margin ? y - margin : 0);
        app->dirty = true;
    }
    if (!app->field_input) return 0;
    int64_t top = (int64_t)y + frame.y - app->viewport.vertical.offset;
    if (top < frame.y) top = frame.y;
    if (top >= frame.y + frame.h) top = frame.y + frame.h - 1;
    if (h > frame.y + frame.h - top) h = (int)(frame.y + frame.h - top);
    if (x < 0) x = 0;
    if (x >= frame.w) x = frame.w - 1;
    float scale = app->host.coordinate_scale;
    SDL_Rect area = {(int)((frame.x + x) * scale), (int)(top * scale), 1, (int)(h * scale)};
    if (area.h < 1) area.h = 1;
    return SDL_SetTextInputArea(app->window, &area, 0) ? 0 : -1;
}

static void copy_field(viewer *app, const char *text, bool cut) {
    size_t a, b;
    if (sb_view_field_selection(app->view, app->editing, &a, &b) || a == b) return;
    if (a > b) { size_t tmp = a; a = b; b = tmp; }
    char *copy = malloc(b - a + 1);
    if (!copy) return;
    memcpy(copy, text + a, b - a);
    copy[b - a] = 0;
    if (!SDL_SetClipboardText(copy)) fprintf(stderr, "Copy failed: %s\n", SDL_GetError());
    else if (cut) sb_view_field_insert(app->view, "");
    free(copy);
}

static void insert(viewer *app, const char *text) {
    if (text && *text && sb_view_field_insert(app->view, text))
        fprintf(stderr, "Cannot insert text. Fields accept up to 1024 bytes of UTF-8.\n");
}

static bool field_key(viewer *app, const SDL_KeyboardEvent *key, const char *text) {
    bool shortcut = (key->mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
    bool extend = (key->mod & SDL_KMOD_SHIFT) != 0;
    bool readonly = sb_view_field_readonly(app->view, app->editing);
    if (app->preediting) {
        if (key->scancode == SDL_SCANCODE_ESCAPE) {
            viewer_cancel_preedit(app);
            return true;
        }
        if (!shortcut && key->scancode != SDL_SCANCODE_TAB) return true;
        viewer_cancel_preedit(app);
    }
    if (shortcut) {
        switch (key->scancode) {
        case SDL_SCANCODE_A: sb_view_field_select(app->view, 0, strlen(text)); return true;
        case SDL_SCANCODE_C: copy_field(app, text, false); return true;
        case SDL_SCANCODE_X:
            if (!readonly) copy_field(app, text, true);
            return true;
        case SDL_SCANCODE_V: {
            if (readonly) return true;
            char *paste = SDL_GetClipboardText();
            insert(app, paste);
            SDL_free(paste);
            return true;
        }
        default: break;
        }
    }
    sb_field_action action;
    switch (key->scancode) {
    case SDL_SCANCODE_LEFT: action = shortcut ? SB_FIELD_HOME : SB_FIELD_LEFT; break;
    case SDL_SCANCODE_RIGHT: action = shortcut ? SB_FIELD_END : SB_FIELD_RIGHT; break;
    case SDL_SCANCODE_HOME: action = SB_FIELD_HOME; break;
    case SDL_SCANCODE_END: action = SB_FIELD_END; break;
    case SDL_SCANCODE_BACKSPACE: action = SB_FIELD_BACKSPACE; break;
    case SDL_SCANCODE_DELETE: action = SB_FIELD_DELETE; break;
    case SDL_SCANCODE_SPACE: case SDL_SCANCODE_UP: case SDL_SCANCODE_DOWN: return true;
    default: return false;
    }
    if (!readonly || (action != SB_FIELD_BACKSPACE && action != SB_FIELD_DELETE))
        sb_view_field_edit(app->view, action, extend);
    return true;
}

bool viewer_field_event(viewer *app, const SDL_Event *event) {
    if (!app->editing || app->finding || !app->ui.active) return false;
    SDL_WindowID id = SDL_GetWindowID(app->window);
    if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN && event->button.windowID == id)
        viewer_cancel_preedit(app);
    const char *text = sb_view_field_value(app->view, app->editing);
    if (!text || sb_view_focused(app->view) != app->editing) return false;
    bool readonly = sb_view_field_readonly(app->view, app->editing);
    if (readonly && ((event->type == SDL_EVENT_TEXT_INPUT && event->text.windowID == id) ||
                     (event->type == SDL_EVENT_TEXT_EDITING && event->edit.windowID == id)))
        return true;
    if (event->type == SDL_EVENT_TEXT_INPUT && event->text.windowID == id) {
        app->preediting = false;
        sb_view_field_preedit(app->view, NULL);
        insert(app, event->text.text);
    } else if (event->type == SDL_EVENT_TEXT_EDITING && event->edit.windowID == id) {
        const char *preview = event->edit.text;
        app->preediting = preview && *preview;
        if (sb_view_field_preedit(app->view, preview)) viewer_cancel_preedit(app);
    } else if (event->type != SDL_EVENT_KEY_DOWN || event->key.windowID != id ||
               !field_key(app, &event->key, text)) return false;
    app->reveal_field = app->dirty = true;
    return true;
}
