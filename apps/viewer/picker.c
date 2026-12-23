#include "viewer.h"
#include <math.h>
#include <string.h>

/* Popup records are smaller than document strings. Only their display copy
 * is shortened. The row identifier maps back to the original option. */
static void menu_label(struct desk_menu_item *item, const char *label) {
    if (!*label) label = "(empty)";
    size_t n = strlen(label);
    bool truncated = n >= sizeof item->label;
    if (truncated) {
        n = sizeof item->label - 4;
        while (n && ((unsigned char)label[n] & 0xc0) == 0x80) --n;
    }
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)label[i];
        item->label[i] = c < 32 || c == 127 ? ' ' : label[i];
    }
    if (truncated) memcpy(item->label + n, "...", 4);
}

void viewer_picker_cancel(viewer *app) {
    if (desk_popup_active(&app->picker)) app->dirty = true;
    desk_popup_cancel(&app->picker);
    app->picker_target = 0;
}

void viewer_picker_open(viewer *app) {
    size_t target = sb_view_focused(app->view);
    size_t count = sb_view_option_count(app->view, target);
    size_t selected = sb_view_selected_index(app->view, target);
    struct desk_menu_item items[DESK_POPUP_ITEMS] = {0};
    struct desk_rect frame = app->page.frame;
    int x, y, w, h;
    if (!count || count > DESK_POPUP_ITEMS ||
        sb_view_control_box(app->view, target, &x, &y, &w, &h)) return;
    for (size_t i = 0; i < count; ++i) {
        items[i].id = (uint32_t)i + 1;
        if (i == selected) items[i].flags |= DESK_MENU_CHECKED;
        if (sb_view_option_disabled(app->view, target, i)) items[i].flags |= DESK_MENU_DISABLED;
        menu_label(&items[i], sb_view_option_label(app->view, target, i));
    }
    int64_t top = (int64_t)y - app->viewport.vertical.offset;
    if (top < 0 || top + h > frame.h) {
        desk_scrollbar_set(&app->viewport.vertical, y < 0 ? 0 : y);
        top = (int64_t)y - app->viewport.vertical.offset;
    }
    int64_t bottom = top + h;
    if (bottom < 0 || bottom > frame.h) bottom = frame.h;
    const struct desk_font *font = desk_theme_silver.body;
    int height = 8 + (int)count * (font->line_height + 10);
    if (bottom + height > frame.h && top >= height) bottom = top - height;
    if (x < 0 || x >= frame.w) x = 0;
    if (desk_popup_open(&app->picker, items, (unsigned)count, frame.x + x,
                        frame.y + (int)bottom, frame, font, 1)) return;
    /* Use the toolkit navigation path so scroll and highlight stay in sync. */
    if (selected < count && !(items[selected].flags & DESK_MENU_DISABLED)) {
        struct srv_key_event down = {.flags = SRV_KEY_DOWN_EVENT, .usage = SRV_KEY_DOWN};
        for (size_t i = 0; i < count && app->picker.selected != (int)selected; ++i)
            desk_popup_key(&app->picker, &down);
    }
    app->picker_target = target;
    app->dirty = true;
    SDL_SetCursor(SDL_GetDefaultCursor());
}

/* Closed selects change immediately on an ordinary arrow or Home/End.
 * The popup keeps a separate highlight until the user confirms. */
bool viewer_picker_step(viewer *app, SDL_Scancode code) {
    size_t target = sb_view_focused(app->view);
    size_t count = sb_view_option_count(app->view, target);
    if (count == SIZE_MAX) return false;
    size_t current = sb_view_selected_index(app->view, target);
    bool reverse = code == SDL_SCANCODE_UP || code == SDL_SCANCODE_END;
    size_t next = current;
    if (code == SDL_SCANCODE_HOME || code == SDL_SCANCODE_END || current >= count)
        next = reverse ? count : 0;
    else if (!reverse) ++next;
    while (reverse ? next > 0 : next < count) {
        size_t i = reverse ? --next : next++;
        if (!sb_view_option_disabled(app->view, target, i)) {
            if (!sb_view_choose(app->view, target, i)) app->dirty = true;
            break;
        }
    }
    return true;
}

static bool picker_key(viewer *app, const SDL_KeyboardEvent *event, struct desk_menu_result *result) {
    SDL_Scancode code = event->scancode;
    if (event->type == SDL_EVENT_KEY_UP) return true;
    if ((event->mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) || code == SDL_SCANCODE_TAB) {
        viewer_picker_cancel(app);
        return false;
    }
    struct srv_key_event key = {
        .abi_version = SRV_KEY_EVENT_VERSION, .struct_size = sizeof(key),
        .usage = code == SDL_SCANCODE_KP_ENTER ? SRV_KEY_ENTER : (uint32_t)code,
        .flags = SRV_KEY_DOWN_EVENT | (event->repeat ? SRV_KEY_REPEAT : 0)
    };
    if (event->key >= 32 && event->key < 127) key.codepoint = event->key;
    *result = desk_popup_key(&app->picker, &key);
    return true;
}

bool viewer_picker_event(viewer *app, const SDL_Event *event) {
    struct desk_popup *popup = &app->picker;
    if (!desk_popup_active(popup)) return false;
    SDL_WindowID id = SDL_GetWindowID(app->window);
    struct desk_menu_result result = {0};
    switch (event->type) {
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        if (event->window.windowID == id) viewer_picker_cancel(app);
        return false;
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP:
        if (event->key.windowID != id) return true;
        if (!picker_key(app, &event->key, &result)) return false;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (event->button.windowID != id || event->button.button != SDL_BUTTON_LEFT) return true;
        bool down = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        result = desk_popup_pointer(popup, (struct desk_widget_event){
            .type = DESK_WIDGET_POINTER, .down = down, .pressed = down,
            .x = viewer_coordinate(app, event->button.x), .y = viewer_coordinate(app, event->button.y)});
        break;
    }
    case SDL_EVENT_MOUSE_MOTION: {
        if (event->motion.windowID != id || popup->swallow_release) return true;
        bool down = (event->motion.state & SDL_BUTTON_LMASK) != 0;
        if (!down && (popup->armed || popup->scroll_capture)) {
            viewer_picker_cancel(app);
            return true;
        }
        result = desk_popup_pointer(popup, (struct desk_widget_event){
            .type = DESK_WIDGET_POINTER, .down = down,
            .x = viewer_coordinate(app, event->motion.x), .y = viewer_coordinate(app, event->motion.y)});
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
        if (event->wheel.windowID != id) return true;
        double pixels = (event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? 32.0 : -32.0) * event->wheel.y;
        if (isfinite(pixels))
            result = desk_popup_scroll(popup, pixels < -8192 ? -8192 : pixels > 8192 ? 8192 : (int)pixels);
        break;
    }
    case SDL_EVENT_TEXT_INPUT: case SDL_EVENT_TEXT_EDITING: return true;
    default: return false;
    }
    if (result.action && app->picker_target == sb_view_focused(app->view))
        sb_view_choose(app->view, app->picker_target, result.action - 1);
    if (result.redraw || result.action) app->dirty = true;
    if (!desk_popup_active(popup)) app->picker_target = 0;
    return true;
}
