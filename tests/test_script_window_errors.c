#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#define SDL_MAIN_HANDLED
#include "preview.h"
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void path(char *out, size_t size, const char *root, const char *name) {
    int n = snprintf(out, size, "%s/%s", root, name);
    assert(n > 0 && (size_t)n < size);
}
static void write_file(const char *root, const char *name, const char *text) {
    char full[1024];
    path(full, sizeof full, root, name);
    FILE *file = fopen(full, "wb");
    assert(file);
    size_t length = strlen(text);
    assert(fwrite(text, 1, length, file) == length && !fclose(file));
}
static void failed_open(const char *root, const char *entry) {
    script_preview preview = {0};
    assert(preview_open(&preview, root, entry, 1) != 0);
    preview_close(&preview);
}
static void click(script_preview *preview, size_t target, uint64_t now) {
    int x, y, w, h;
    viewer *app = &preview->app;
    assert(!sb_view_control_box(app->view, target, &x, &y, &w, &h));
    SDL_Event event = {0};
    event.button.windowID = SDL_GetWindowID(app->window);
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = (app->page.frame.x + x + w / 2) * app->host.coordinate_scale;
    event.button.y = (app->page.frame.y + y + h / 2 - app->viewport.vertical.offset) * app->host.coordinate_scale;
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    assert(!preview_dispatch(preview, &event, now));
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    assert(!preview_dispatch(preview, &event, now));
}
static Uint32 SDLCALL quit_timer(void *context, SDL_TimerID timer, Uint32 interval) {
    (void)context; (void)timer; (void)interval;
    SDL_Event event = {0};
    event.type = SDL_EVENT_QUIT;
    (void)SDL_PushEvent(&event);
    return 0;
}
static void run_loop(const char *root) {
    script_preview preview = {0};
    assert(!preview_open(&preview, root, "loop.html", 1));
    SDL_FlushEvent(SDL_EVENT_QUIT);
    SDL_TimerID quit = SDL_AddTimer(300, quit_timer, NULL);
    assert(quit);
    assert(!preview_run(&preview));
    (void)SDL_RemoveTimer(quit); /* It may already have expired. */
    assert(preview.app.quit);
    assert(strstr(sb_view_text(preview.app.view), "Finished"));
    assert(!strstr(sb_view_text(preview.app.view), "Working"));
    preview_close(&preview);
}
static void custom_validation(const char *root) {
    write_file(root, "required.html",
        "<form id=log method=post><input id=moon name=moon type=checkbox required>"
        "<button>Preview</button></form><p id=note>Waiting</p>"
        "<script defer src='required.js'></script>");
    write_file(root, "required.js",
        "let note=document.getElementById('note'); let moon=document.getElementById('moon');"
        "moon.addEventListener('invalid',function(e){"
        "if(e.target.required){e.preventDefault(); note.textContent='Confirm visibility';}});"
        "document.getElementById('log').addEventListener('submit',function(e){"
        "note.textContent='Recorded locally';});");
    script_preview preview = {0};
    assert(!preview_open(&preview, root, "required.html", 1));
    sb_view *v = preview.app.view;
    size_t moon = sb_view_focus_next(v, 0), send = sb_view_focus_next(v, 0);
    assert(moon && send && sb_view_value_missing(v, moon));
    click(&preview, send, 1);
    assert(!preview.app.form_notice[0] && strstr(sb_view_text(v), "Confirm visibility"));
    assert(!viewer_present(&preview.app));
    click(&preview, moon, 2);
    assert(!sb_view_value_missing(v, moon));
    click(&preview, send, 3);
    assert(strstr(sb_view_text(v), "Recorded locally"));
    assert(!strcmp(preview.app.form_notice, "Offline POST   moon=on"));
    preview_close(&preview);
}
int main(void) {
    char temp[] = "/tmp/srvr-script-window-errors-XXXXXX";
    char *root = mkdtemp(temp);
    assert(root);
    const char *names[] = {"no-script.html", "bad.html", "bad.js", "throw.html", "throw.js",
                           "good.html", "good.js", "loop.html", "loop.js", "required.html", "required.js"};
    write_file(root, "no-script.html", "<p>Missing</p><script defer src='missing.js'></script>");
    write_file(root, "bad.html", "<p>Bad</p><script defer src='bad.js'></script>");
    write_file(root, "bad.js", "let broken=;");
    write_file(root, "throw.html", "<p>Throw</p><script defer src='throw.js'></script>");
    write_file(root, "throw.js", "throw 1;");
    write_file(root, "good.html", "<p id=report>Waiting</p><input type=checkbox id=moon>"
                                  "<script defer src='good.js'></script>");
    write_file(root, "good.js",
        "let report=document.getElementById('report'); let moon=document.getElementById('moon');"
        "let count=0; function late(){report.textContent='Late';}"
        "function fail(){count=count+1; throw 7;}"
        "function recover(){count=count+1; report.textContent='Recovered '+count;}"
        "function clicked(e){setTimeout(late,100); throw 8;}"
        "moon.addEventListener('click',clicked); setTimeout(fail,10); setTimeout(recover,20);");
    write_file(root, "loop.html", "<p id=report>Waiting</p><script defer src='loop.js'></script>");
    write_file(root, "loop.js",
        "let report=document.getElementById('report');"
        "function finish(){report.textContent='Finished';}"
        "function update(){report.textContent='Working'; queueMicrotask(finish);}"
        "setTimeout(update,20);");
    SDL_SetMainReady();
    failed_open(root, "missing.html");
    failed_open(root, "no-script.html");
    failed_open(root, "bad.html");
    failed_open(root, "throw.html");

    script_preview preview = {0};
    assert(!preview_open(&preview, root, "good.html", 1));
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(preview.app.window);
    assert(!preview_dispatch(&preview, &focus, 0));
    assert(!viewer_present(&preview.app));
    int wait = -2;
    assert(!preview_tick(&preview, 0, &wait) && wait == 10);
    size_t target = sb_view_focus_next(preview.app.view, 0);
    assert(target && !strcmp(sb_view_element_id(preview.app.view, target), "moon"));
    click(&preview, target, 1);
    assert(strstr(preview.app.form_notice, "Script") && strstr(preview.app.form_notice, "UncaughtException"));
    assert(sb_view_checked(preview.app.view, target) == 1);
    assert(preview_tick(&preview, 0, &wait) != 0);
    assert(!preview_tick(&preview, 9, &wait) && wait == 1);
    assert(!preview_tick(&preview, 10, &wait) && wait == 10);
    assert(strstr(preview.app.form_notice, "Script") && strstr(preview.app.form_notice, "UncaughtException"));
    assert(!preview_tick(&preview, 10, &wait) && wait == 10);
    assert(!preview_tick(&preview, 20, &wait) && wait == 81);
    assert(strstr(sb_view_text(preview.app.view), "Recovered 2"));
    assert(!preview_tick(&preview, 20, &wait) && wait == 81);
    assert(!viewer_present(&preview.app));
    preview_close(&preview); /* A timer is still pending. */
    run_loop(root);
    custom_validation(root);

    char full[1024];
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
        path(full, sizeof full, root, names[i]);
        assert(!unlink(full));
    }
    assert(!rmdir(root));
    puts("script preview errors passed");
    return 0;
}
