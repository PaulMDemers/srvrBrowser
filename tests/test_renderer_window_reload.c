#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#define SDL_MAIN_HANDLED
#include "window.h"
#include "renderer_css_work.h"
#include "renderer_paint_work.h"
#ifdef SB_RENDER_XPC
#include "renderer_xpc_admission.h"
#endif
#include "input.h"
#include "wire.h"
#include <srvr_browser/srvrui.h>
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void write_bytes(const char *path, const void *bytes, size_t length) {
    FILE *file = fopen(path, "wb");
    assert(file && fwrite(bytes, 1, length, file) == length && !fclose(file));
}
static void wait_status(render_window *app, int expected) {
    uint64_t deadline = SDL_GetTicks() + 10000;
    do {
        assert(render_window_step(app, 25));
        if (!app->loading && app->status == expected) return;
    } while (SDL_GetTicks() < deadline);
    assert(!"reload timed out or returned unexpected status");
}
static void key(render_window *app, SDL_Keycode keycode, SDL_Scancode scan) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = SDL_GetWindowID(app->window);
    event.key.key = keycode;
    event.key.scancode = scan;
    assert(render_window_dispatch(app, &event));
}
static void gui_reload(render_window *app) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.windowID = SDL_GetWindowID(app->window);
    event.key.key = SDLK_R;
    event.key.scancode = SDL_SCANCODE_R;
    event.key.mod = SDL_KMOD_GUI;
    assert(render_window_dispatch(app, &event));
}
static void wheel(render_window *app, float y) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.windowID = SDL_GetWindowID(app->window);
    event.wheel.y = y;
    assert(render_window_dispatch(app, &event));
}
static void click_toolbar(render_window *app) {
    struct desk_rect box = app->button.frame;
    SDL_Event event = {0};
    event.button.windowID = SDL_GetWindowID(app->window);
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = (box.x + box.w / 2) * app->host.coordinate_scale;
    event.button.y = (box.y + box.h / 2) * app->host.coordinate_scale;
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    assert(render_window_dispatch(app, &event));
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    assert(render_window_dispatch(app, &event));
}
static void resize(render_window *app, int width, int height) {
    assert(SDL_SetWindowSize(app->window, width, height) && SDL_SyncWindow(app->window));
    SDL_Event event = {0};
    event.type = SDL_EVENT_WINDOW_RESIZED;
    event.window.windowID = SDL_GetWindowID(app->window);
    event.window.data1 = width;
    event.window.data2 = height;
    assert(render_window_dispatch(app, &event));
    wait_status(app, RENDER_OK);
}
static void compare(render_window *app, const unsigned char *html, size_t length) {
    const render_frame *frame = &app->frame;
    assert(frame->pixels && frame->id == app->id && frame->scroll == app->scroll);
    assert(app->length == length && !memcmp(app->html, html, length));
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, (int)frame->width));
    size_t count = (size_t)frame->width * frame->height;
    uint32_t *pixels = calloc(count, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init(&canvas, pixels, (int)frame->width, (int)frame->height, (int)frame->width));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, (int)frame->width, (int)frame->height},
                            (int)frame->scroll));
    assert(frame->document_height == (uint32_t)sb_view_height(view));
    assert(!memcmp(frame->pixels, pixels, count * sizeof *pixels));
    free(pixels);
    sb_view_destroy(view);
}
typedef struct { render_frame frame; uint32_t *pixels; } saved_frame;
static saved_frame snapshot(const render_window *app) {
    saved_frame saved = {.frame = app->frame};
    size_t bytes = (size_t)app->frame.width * app->frame.height * sizeof *app->frame.pixels;
    saved.pixels = malloc(bytes);
    assert(saved.pixels);
    memcpy(saved.pixels, app->frame.pixels, bytes);
    return saved;
}
static void preserved(const render_window *app, const saved_frame *saved,
                      const unsigned char *html, size_t length, uint32_t scroll) {
    const render_frame *f = &app->frame, *old = &saved->frame;
    assert(app->scroll == scroll && app->length == length && !memcmp(app->html, html, length));
    assert(f->pixels == old->pixels && f->id == old->id && f->width == old->width &&
           f->height == old->height && f->scroll == old->scroll && f->document_height == old->document_height);
    assert(!memcmp(f->pixels, saved->pixels, (size_t)f->width * f->height * sizeof *f->pixels));
}
static void capture(render_window *app, const char *directory, const char *name) {
    if (!directory) return;
    char path[1024];
    int n = snprintf(path, sizeof path, "%s/%s.bmp", directory, name);
    assert(n > 0 && (size_t)n < sizeof path);
    assert(SDL_SaveBMP(SDL_GetWindowSurface(app->window), path));
}
#ifdef SB_RENDER_XPC
static void busy_reload(void *context) {
    render_window *app = context;
    click_toolbar(app);
    wait_status(app, RENDER_BUSY);
    assert(!app->reloading && !app->candidate.bytes);
    assert(!strcmp(app->ui.controls[0].label, "Retry"));
}
#endif
int renderer_window_reload_test(const char *helper, const char *fixture, const char *directory) {
    size_t original_length = 0;
    unsigned char *original = render_load_file(fixture, &original_length);
    assert(original && original_length);
    char *cwd = getcwd(NULL, 0);
    assert(cwd);
    char temporary[] = "/tmp/srvr-render-reload-XXXXXX";
    assert(mkdtemp(temporary));
    char path[1024], replacement_path[1024];
    assert(snprintf(path, sizeof path, "%s/page.html", temporary) > 0);
    assert(snprintf(replacement_path, sizeof replacement_path, "%s/new.html", temporary) > 0);
    write_bytes(path, original, original_length);
    unsigned char *initial = malloc(original_length);
    assert(initial);
    memcpy(initial, original, original_length);
    SDL_SetMainReady();
    assert(SDL_Init(SDL_INIT_VIDEO) && !chdir(temporary));
    render_window app = {0};
    assert(render_window_open_file(&app, helper, "page.html", initial, original_length, 3000));
    assert(!chdir(cwd));
    free(cwd);
    SDL_Event focus = {0};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = SDL_GetWindowID(app.window);
    assert(render_window_dispatch(&app, &focus));
    wait_status(&app, RENDER_OK);
    compare(&app, original, original_length);
    resize(&app, 320, 240);
    wheel(&app, -1);
    wait_status(&app, RENDER_OK);
    assert(app.scroll == 40);
    compare(&app, original, original_length);
    capture(&app, directory, "reload-before");

    assert(!unlink(path));
    saved_frame saved = snapshot(&app);
    key(&app, SDLK_R, SDL_SCANCODE_R);
    wait_status(&app, RENDER_FILE_ERROR);
    preserved(&app, &saved, original, original_length, 40);
    capture(&app, directory, "reload-missing");
    free(saved.pixels);
    key(&app, SDLK_HOME, SDL_SCANCODE_HOME);
    wait_status(&app, RENDER_OK);
    compare(&app, original, original_length);
    resize(&app, 360, 260);
    compare(&app, original, original_length);

    write_bytes(path, "", 0);
    saved = snapshot(&app);
    click_toolbar(&app); /* Retry uses the same path. */
    wait_status(&app, RENDER_FILE_ERROR);
    preserved(&app, &saved, original, original_length, 0);
    free(saved.pixels);
    int fd = open(path, O_WRONLY | O_TRUNC);
    assert(fd >= 0 && !ftruncate(fd, WIRE_MAX_INPUT + 1) && !close(fd));
    saved = snapshot(&app);
    key(&app, SDLK_R, SDL_SCANCODE_R);
    wait_status(&app, RENDER_FILE_ERROR);
    preserved(&app, &saved, original, original_length, 0);
    free(saved.pixels);
    assert(!unlink(path) && !mkdir(path, 0700));
    saved = snapshot(&app);
    key(&app, SDLK_R, SDL_SCANCODE_R);
    wait_status(&app, RENDER_FILE_ERROR);
    preserved(&app, &saved, original, original_length, 0);
    free(saved.pixels);
    assert(!rmdir(path) && !mkfifo(path, 0600));
    saved = snapshot(&app);
    key(&app, SDLK_R, SDL_SCANCODE_R);
    wait_status(&app, RENDER_FILE_ERROR);
    preserved(&app, &saved, original, original_length, 0);
    free(saved.pixels);
    assert(!unlink(path));

    wheel(&app, -1);
    wait_status(&app, RENDER_OK);
    assert(app.scroll == 40);
    compare(&app, original, original_length);
    char deep[800];
    for (size_t i = 0; i < sizeof deep; i += 5) memcpy(deep + i, "<div>", 5);
    write_bytes(path, deep, sizeof deep);
    saved = snapshot(&app);
    key(&app, SDLK_R, SDL_SCANCODE_R);
    assert(app.loading && app.scroll == 40);
    wheel(&app, -1);
    key(&app, SDLK_HOME, SDL_SCANCODE_HOME);
    assert(app.loading && app.scroll == 40);
    wait_status(&app, RENDER_REJECTED);
    assert(!strcmp(app.ui.controls[0].label, "Retry"));
    preserved(&app, &saved, original, original_length, 40);
    free(saved.pixels);

    size_t css_length = 0;
    unsigned char *css_page = renderer_css_page(&css_length);
    assert(css_page && css_length);
    write_bytes(path, css_page, css_length);
    free(css_page);
    saved = snapshot(&app);
    click_toolbar(&app);
    wait_status(&app, RENDER_REJECTED);
    assert(!strcmp(app.ui.controls[0].label, "Retry"));
    preserved(&app, &saved, original, original_length, 40);
    capture(&app, directory, "reload-css-limit");
    free(saved.pixels);

    size_t paint_length = 0;
    unsigned char *paint_page = renderer_paint_page(&paint_length);
    assert(paint_page && paint_length);
    assert(app.frame.width == 360 && app.frame.height == 260 - RENDER_BAR_HEIGHT);
    write_bytes(path, paint_page, paint_length);
    free(paint_page);
    saved = snapshot(&app);
    click_toolbar(&app);
    wait_status(&app, RENDER_REJECTED);
    assert(!strcmp(app.ui.controls[0].label, "Retry"));
    preserved(&app, &saved, original, original_length, 40);
    capture(&app, directory, "reload-paint-limit");
    free(saved.pixels);

    char next[8192];
    int used = snprintf(next, sizeof next, "<style>body{background-color:#245b47;color:#ffffff}</style><h1>New report</h1>");
    assert(used > 0);
    for (int i = 0; i < 60; ++i) {
        int n = snprintf(next + used, sizeof next - (size_t)used, "<p>Fresh observation %d</p>", i);
        assert(n > 0 && (size_t)n < sizeof next - (size_t)used);
        used += n;
    }
    write_bytes(replacement_path, next, (size_t)used);
    assert(!rename(replacement_path, path));
#ifdef SB_RENDER_XPC
    saved = snapshot(&app);
    renderer_xpc_admission(busy_reload, &app);
    preserved(&app, &saved, original, original_length, 40);
    capture(&app, directory, "reload-busy");
    free(saved.pixels);
#endif
    click_toolbar(&app);
    wait_status(&app, RENDER_OK);
    assert(app.scroll == 0 && !strcmp(app.ui.controls[0].label, "Reload"));
    compare(&app, (const unsigned char *)next, (size_t)used);
    capture(&app, directory, "reload-success");
    const char disk_edit[] = "<style>body{background-color:#4d365f;color:#ffffff}</style>"
                             "<p>Latest disk edit</p>";
    write_bytes(path, disk_edit, strlen(disk_edit));
    wheel(&app, -1);
    wait_status(&app, RENDER_OK);
    assert(app.scroll == 40);
    compare(&app, (const unsigned char *)next, (size_t)used);
    resize(&app, 320, 240);
    assert(app.scroll == 40);
    compare(&app, (const unsigned char *)next, (size_t)used);
    gui_reload(&app);
    assert(app.loading && app.scroll == 40);
    wait_status(&app, RENDER_OK);
    assert(app.scroll == 0 && !strcmp(app.ui.controls[0].label, "Reload"));
    compare(&app, (const unsigned char *)disk_edit, strlen(disk_edit));
    render_window_close(&app);
    SDL_Quit();
    free(original);
    assert(!unlink(path) && !rmdir(temporary));
    puts("renderer window reload passed");
    return 0;
}

#ifndef SB_RENDER_XPC
int main(int argc, char **argv) {
    assert((argc == 3 || argc == 4) && argv[1][0] == '/');
    return renderer_window_reload_test(argv[1], argv[2], argc == 4 ? argv[3] : NULL);
}
#endif
