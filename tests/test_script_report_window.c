#define SDL_MAIN_HANDLED
#include "script_window_helpers.h"

static void text(script_preview *preview, bool preedit, const char *value) {
    SDL_Event event = {0};
    if (preedit) {
        event.type = SDL_EVENT_TEXT_EDITING;
        event.edit.windowID = SDL_GetWindowID(preview->app.window);
        event.edit.text = value;
    } else {
        event.type = SDL_EVENT_TEXT_INPUT;
        event.text.windowID = SDL_GetWindowID(preview->app.window);
        event.text.text = value;
    }
    dispatch(preview, &event, 0);
}
static size_t focused_id(script_preview *preview, const char *id) {
    size_t node = sb_view_focused(preview->app.view);
    assert(node && sb_view_element_id(preview->app.view, node));
    assert(!strcmp(sb_view_element_id(preview->app.view, node), id));
    return node;
}
int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *directory = argc == 3 ? argv[2] : NULL;
    SDL_SetMainReady();
    script_preview preview;
    assert(!preview_open(&preview, argv[1], "script-report-form.html", 2));
    startup_geometry(&preview);
    assert(strstr(sb_view_text(preview.app.view), "Moon / clear"));
    assert(!strstr(sb_view_text(preview.app.view), "Scripts required"));
    frame(&preview, directory, "report-wide-initial");
    resize(&preview, 320, 240, 0);
    focus(&preview, 0);
    frame(&preview, directory, "report-initial");

    key(&preview, SDL_SCANCODE_TAB, 0, 0);
    size_t field = focused_id(&preview, "target");
    assert(!strcmp(sb_view_field_value(preview.app.view, field), "Moon"));
    key(&preview, SDL_SCANCODE_A, SDL_KMOD_GUI, 0);
    text(&preview, true, "\xe6\x9d\xb1\xe4\xba\xac");
    assert(preview.app.preediting && !strcmp(sb_view_field_value(preview.app.view, field), "Moon"));
    assert(strstr(sb_view_text(preview.app.view), "Moon / clear"));
    key(&preview, SDL_SCANCODE_ESCAPE, 0, 0);
    assert(!preview.app.preediting && !strcmp(sb_view_field_value(preview.app.view, field), "Moon"));
    key(&preview, SDL_SCANCODE_BACKSPACE, 0, 0);
    assert(!strcmp(sb_view_field_value(preview.app.view, field), ""));
    key(&preview, SDL_SCANCODE_TAB, 0, 0);
    size_t select = focused_id(&preview, "sky");
    key(&preview, SDL_SCANCODE_TAB, 0, 0);
    size_t button = focused_id(&preview, "preview");
    key(&preview, SDL_SCANCODE_RETURN, 0, 0);
    assert(strstr(sb_view_text(preview.app.view), "Choose a target") && !preview.app.form_notice[0]);
    frame(&preview, directory, "report-required");

    key(&preview, SDL_SCANCODE_TAB, SDL_KMOD_SHIFT, 0);
    assert(focused_id(&preview, "sky") == select);
    key(&preview, SDL_SCANCODE_TAB, SDL_KMOD_SHIFT, 0);
    assert(focused_id(&preview, "target") == field);
    text(&preview, false, "Mars");
    assert(!strcmp(sb_view_field_value(preview.app.view, field), "Mars"));
    assert(strstr(sb_view_text(preview.app.view), "Mars / clear"));
    key(&preview, SDL_SCANCODE_TAB, 0, 0);
    assert(focused_id(&preview, "sky") == select);
    key(&preview, SDL_SCANCODE_RETURN, 0, 0);
    assert(preview.app.picker.opened && preview.app.picker_target == select);
    frame(&preview, directory, "report-popup");
    key(&preview, SDL_SCANCODE_DOWN, 0, 0);
    key(&preview, SDL_SCANCODE_RETURN, 0, 0);
    assert(!preview.app.picker.opened && sb_view_selected_index(preview.app.view, select) == 1);
    assert(!strcmp(sb_view_option_value(preview.app.view, select, 1), "hazy"));
    assert(strstr(sb_view_text(preview.app.view), "Mars / hazy"));
    key(&preview, SDL_SCANCODE_TAB, 0, 0);
    assert(focused_id(&preview, "preview") == button);
    key(&preview, SDL_SCANCODE_RETURN, 0, 0);
    assert(strstr(sb_view_text(preview.app.view), "Ready to record"));
    sb_form_data data;
    char body[128];
    assert(!sb_view_encode_form(preview.app.view, button, &data, body, sizeof body));
    assert(data.post && !strcmp(data.action, "/observations") && !strcmp(body, "target=Mars&sky=hazy"));
    assert(strstr(preview.app.form_notice, "target=Mars&sky=hazy"));
    frame(&preview, directory, "report-preview");
    resize(&preview, 800, 600, 0);
    assert(strstr(preview.app.form_notice, "target=Mars&sky=hazy"));
    frame(&preview, directory, "report-wide-preview");
    preview_close(&preview);
    puts("script report window passed");
    return 0;
}
