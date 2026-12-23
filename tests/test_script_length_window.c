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
static void feedback(script_preview *preview, const char *expected) {
    assert(strstr(sb_view_text(preview->app.view), expected));
}
int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *directory = argc == 3 ? argv[2] : NULL;
    SDL_SetMainReady();
    script_preview preview;
    assert(!preview_open(&preview, argv[1], "tag.html", 2));
    startup_geometry(&preview);
    feedback(&preview, "Use 3 to 6 characters, like OWL or HERON.");
    frame(&preview, directory, "tag-wide");
    resize(&preview, 320, 480, 0);
    focus(&preview, 0);
    key(&preview, SDL_SCANCODE_TAB, 0, 0);
    size_t field = sb_view_focused(preview.app.view);
    assert(field && !strcmp(sb_view_element_id(preview.app.view, field), "tag"));
    text(&preview, false, "A");
    feedback(&preview, "Add 2 more");
    text(&preview, true, "東京");
    assert(preview.app.preediting && !strcmp(sb_view_field_value(preview.app.view, field), "A"));
    feedback(&preview, "Add 2 more");
    key(&preview, SDL_SCANCODE_ESCAPE, 0, 0);
    assert(!preview.app.preediting);
    key(&preview, SDL_SCANCODE_RETURN, 0, 0);
    assert(!strcmp(preview.app.form_notice, "Use at least 3 characters") &&
           sb_view_focused(preview.app.view) == field);
    feedback(&preview, "Add 2 more");
    frame(&preview, directory, "tag-short");
    key(&preview, SDL_SCANCODE_A, SDL_KMOD_GUI, 0);
    text(&preview, false, "😀");
    assert(!strcmp(sb_view_field_value(preview.app.view, field), "😀"));
    feedback(&preview, "Add 1 more");
    text(&preview, false, "abcdef");
    assert(!strcmp(sb_view_field_value(preview.app.view, field), "😀abcdef"));
    feedback(&preview, "Remove 2");
    key(&preview, SDL_SCANCODE_RETURN, 0, 0);
    assert(!strcmp(preview.app.form_notice, "Use at most 6 characters") &&
           !strcmp(sb_view_field_value(preview.app.view, field), "😀abcdef"));
    frame(&preview, directory, "tag-long");
    key(&preview, SDL_SCANCODE_A, SDL_KMOD_GUI, 0);
    text(&preview, false, "OWL");
    feedback(&preview, "3 of 6 used");
    resize(&preview, 800, 600, 0);
    assert(sb_view_focused(preview.app.view) == field &&
           !strcmp(sb_view_field_value(preview.app.view, field), "OWL"));
    feedback(&preview, "3 of 6 used");
    key(&preview, SDL_SCANCODE_RETURN, 0, 0);
    assert(strstr(preview.app.form_notice, "tag=OWL&place="));
    frame(&preview, directory, "tag-preview");
    preview_close(&preview);
    puts("script length window passed");
    return 0;
}
