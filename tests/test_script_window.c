#define SDL_MAIN_HANDLED
#include "script_window_helpers.h"

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    const char *directory = argc == 3 ? argv[2] : NULL;
    SDL_SetMainReady();
    script_preview preview;
    assert(!preview_open(&preview, argv[1], "script-cancel.html", 2));
    startup_geometry(&preview);
    focus(&preview, 0);
    size_t checkbox = sb_view_focus_next(preview.app.view, 0);
    assert(checkbox && !sb_view_checked(preview.app.view, checkbox));
    assert(strstr(sb_view_text(preview.app.view), "Pending"));
    uint64_t pending = frame(&preview, directory, "preview-pending");
    tick(&preview, 0, -1);
    click(&preview, checkbox, 0);
    assert(!sb_view_checked(preview.app.view, checkbox) &&
           strstr(sb_view_text(preview.app.view), "Pending"));
    click(&preview, checkbox, 0);
    assert(sb_view_checked(preview.app.view, checkbox) == 1 &&
           strstr(sb_view_text(preview.app.view), "Accepted"));
    uint64_t accepted = frame(&preview, directory, "preview-accepted");
    assert(accepted != pending);
    tick(&preview, 24, 1);
    assert(strstr(sb_view_text(preview.app.view), "Accepted"));
    tick(&preview, 25, -1);
    assert(strstr(sb_view_text(preview.app.view), "Complete"));
    uint64_t complete = frame(&preview, directory, "preview-complete");
    assert(complete != accepted);
    resize(&preview, 320, 240, 25);
    assert(strstr(sb_view_text(preview.app.view), "Complete"));
    frame(&preview, directory, "preview-narrow");
    tick(&preview, 25, -1);
    preview_close(&preview);

    assert(!preview_open(&preview, argv[1], "script-submit.html", 2));
    startup_geometry(&preview);
    focus(&preview, 0);
    key(&preview, SDL_SCANCODE_TAB, 0, 0);
    key(&preview, SDL_SCANCODE_TAB, 0, 0);
    size_t button = sb_view_focused(preview.app.view);
    assert(button && sb_view_button_label(preview.app.view, button));
    key(&preview, SDL_SCANCODE_RETURN, 0, 0);
    assert(strstr(sb_view_text(preview.app.view), "Confirm observation") &&
           !preview.app.form_notice[0]);
    frame(&preview, directory, "preview-submit-required");
    key(&preview, SDL_SCANCODE_TAB, SDL_KMOD_SHIFT, 0);
    checkbox = sb_view_focused(preview.app.view);
    assert(checkbox && !sb_view_checked(preview.app.view, checkbox));
    key(&preview, SDL_SCANCODE_SPACE, 0, 0);
    assert(sb_view_checked(preview.app.view, checkbox) == 1);
    key(&preview, SDL_SCANCODE_TAB, 0, 0);
    assert(sb_view_focused(preview.app.view) == button);
    key(&preview, SDL_SCANCODE_RETURN, 0, 0);
    assert(strstr(sb_view_text(preview.app.view), "Ready to record") && preview.app.form_notice[0]);
    sb_form_data data;
    char encoded[128];
    assert(!sb_view_encode_form(preview.app.view, button, &data, encoded, sizeof encoded));
    assert(data.post && !strcmp(data.action, "/observations") &&
           !strcmp(encoded, "moon=yes&action=record"));
    assert(strstr(preview.app.form_notice, "moon=yes&action=record"));
    frame(&preview, directory, "preview-submit-accepted");
    tick(&preview, 0, -1);
    preview_close(&preview);
    viewer static_view;
    assert(!viewer_open_site(&static_view, argv[1], "script-exposure.html", 2));
    assert(strstr(sb_view_text(static_view.view), "Scripts required"));
    viewer_close(&static_view);
    assert(!preview_open(&preview, argv[1], "script-exposure.html", 2));
    startup_geometry(&preview);
    assert(strstr(SDL_GetWindowTitle(preview.app.window), "Local script preview"));
    assert(strstr(sb_view_text(preview.app.view), "Ready") &&
           !strstr(sb_view_text(preview.app.view), "Scripts required"));
    focus(&preview, 0);
    frame(&preview, directory, "exposure-ready");
    key(&preview, SDL_SCANCODE_TAB, 0, 0);
    checkbox = sb_view_focused(preview.app.view);
    assert(checkbox && !strcmp(sb_view_element_id(preview.app.view, checkbox), "shutter"));
    key(&preview, SDL_SCANCODE_TAB, 0, 0);
    button = sb_view_focused(preview.app.view);
    assert(button && !strcmp(sb_view_element_id(preview.app.view, button), "preview"));
    key(&preview, SDL_SCANCODE_RETURN, 0, 0);
    assert(strstr(sb_view_text(preview.app.view), "Start the timer first") &&
           !preview.app.form_notice[0]);
    resize(&preview, 520, 480, 0);
    frame(&preview, directory, "exposure-waiting");
    resize(&preview, 320, 480, 0);
    key(&preview, SDL_SCANCODE_TAB, SDL_KMOD_SHIFT, 30000);
    assert(sb_view_focused(preview.app.view) == checkbox);
    key(&preview, SDL_SCANCODE_SPACE, 0, 30000);
    assert(sb_view_checked(preview.app.view, checkbox) == 1 &&
           strstr(sb_view_text(preview.app.view), "5 seconds"));
    tick(&preview, 30000, 1000);
    frame(&preview, directory, "exposure-running");
    tick(&preview, 31000, 1000);
    assert(strstr(sb_view_text(preview.app.view), "4 seconds"));
    key(&preview, SDL_SCANCODE_SPACE, 0, 31100);
    assert(!sb_view_checked(preview.app.view, checkbox) &&
           strstr(sb_view_text(preview.app.view), "Ready"));
    tick(&preview, 31100, -1);
    key(&preview, SDL_SCANCODE_SPACE, 0, 32000);
    assert(sb_view_checked(preview.app.view, checkbox) == 1 &&
           strstr(sb_view_text(preview.app.view), "5 seconds"));
    for (int i = 0; i < 3; ++i)
        key(&preview, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI, 32000);
    assert(sb_view_zoom(preview.app.view) == 150 && sb_view_focused(preview.app.view) == checkbox);
    tick(&preview, 32000, 1000);
    key(&preview, SDL_SCANCODE_0, SDL_KMOD_GUI, 32000);
    assert(sb_view_zoom(preview.app.view) == 100 && sb_view_focused(preview.app.view) == checkbox);
    key(&preview, SDL_SCANCODE_TAB, 0, 32000);
    assert(sb_view_focused(preview.app.view) == button);
    key(&preview, SDL_SCANCODE_RETURN, 0, 32000);
    assert(strstr(sb_view_text(preview.app.view), "Wait for the timer") &&
           !preview.app.form_notice[0]);
    tick(&preview, 32000, 1000);
    key(&preview, SDL_SCANCODE_TAB, SDL_KMOD_SHIFT, 32000);
    assert(sb_view_focused(preview.app.view) == checkbox);
    for (uint64_t now = 33000; now <= 36000; now += 1000)
        tick(&preview, now, 1000);
    assert(strstr(sb_view_text(preview.app.view), "1 second"));
    tick(&preview, 37000, -1);
    assert(strstr(sb_view_text(preview.app.view), "Complete"));
    frame(&preview, directory, "exposure-complete");
    key(&preview, SDL_SCANCODE_TAB, 0, 37000);
    assert(sb_view_focused(preview.app.view) == button);
    key(&preview, SDL_SCANCODE_RETURN, 0, 37000);
    assert(strstr(preview.app.form_notice, "time=5s"));
    frame(&preview, directory, "exposure-preview");
    key(&preview, SDL_SCANCODE_ESCAPE, 0, 37000);
    assert(!preview.app.form_notice[0]);
    tick(&preview, 37000, -1);
    preview_close(&preview);
    puts("script preview window tests passed");
    return 0;
}
