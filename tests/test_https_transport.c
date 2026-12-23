#define _POSIX_C_SOURCE 200809L
#include "core/internal.h"
#include <srvr_browser/curl.h>
#include <srvr_browser/srvrui.h>
#include <curl/curl.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
static void tick(void) { Sleep(2); }
#else
#include <time.h>
static void tick(void) { nanosleep(&(struct timespec){0, 2000000}, NULL); }
#endif

static int load(sb_site *s, sb_curl *a, const char *path) {
    int status = path ? sb_site_open(s, path, 0) : sb_site_history(s, -1, 0);
    for (int i = 0; i < 2500 && status == 1; ++i) {
        status = sb_curl_pump(a);
        if (status == 1) tick();
    }
    printf("%s -> %d %s %s\n", path ? path : "Back", status, sb_site_path(s), sb_site_message(s));
    assert(status != 1);
    return status;
}
static int finish(sb_curl *a) {
    int status = 1;
    for (int i = 0; i < 2500 && status == 1; ++i) {
        status = sb_curl_pump(a);
        if (status == 1) tick();
    }
    assert(status != 1);
    return status;
}
static size_t submitter(const sb_view *v) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (sb_view_button_label(v, i) && sb_view_focus_y(v, i) >= 0) return i;
    assert(!"missing submit button"); return 0;
}
static size_t by_id(const sb_view *view, const char *id) {
    for (size_t i = 1; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing form control"); return 0;
}
static void edit_form(sb_view *view) {
    size_t where = by_id(view, "where"), cover = by_id(view, "cover"), moon = by_id(view, "moon");
    const char *value = sb_view_field_value(view, where);
    assert(value && !sb_view_focus(view, where) && !sb_view_field_select(view, 0, strlen(value)));
    assert(!sb_view_field_insert(view, "Lake \xe6\x9d\xb1\xe4\xba\xac"));
    assert(!sb_view_choose(view, cover, 2));
    assert(sb_view_activate(view, moon) == SB_HANDLED && sb_view_checked(view, moon) == 1);
}
static void submit_form(sb_site *site, sb_curl *adapter, sb_view *view,
                        const char *form_path, const char *body, int edited, int result) {
    char encoded[SB_POST_LIMIT + 1], old_title[256];
    sb_form_data form;
    assert(!load(site, adapter, form_path));
    assert(!sb_view_layout(view, 320));
    size_t button = submitter(view);
    if (edited) edit_form(view);
    assert(!sb_view_encode_form(view, button, &form, encoded, sizeof encoded));
    assert(form.post && form.length == strlen(body) && !strcmp(encoded, body));
    assert(sb_view_activate(view, button) == SB_SUBMIT_FORM);
    assert(strlen(sb_view_title(view)) < sizeof old_title);
    strcpy(old_title, sb_view_title(view));
    assert(sb_site_submit(site, button, 0) == 1);
    assert(finish(adapter) == result);
    if (result == 0) {
        assert(!strcmp(sb_site_path(site), "receipt") && !strcmp(sb_view_title(view), "Report received"));
    } else {
        assert(!strcmp(sb_site_path(site), form_path + 1) && !strcmp(sb_view_title(view), old_title));
    }
}
static void check_paint(sb_view *v) {
    uint32_t pixels[320 * 400];
    struct desk_canvas canvas;
    assert(!sb_view_layout(v, 320));
    assert(!desk_canvas_init_scaled(&canvas, pixels, 320, 400, 320, 1));
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, 320, 400}, 0));
    assert(pixels[0] == 0x123456 && pixels[319] == 0x123456);
    size_t images = 0;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op != SB_IMAGE) continue;
        assert(c->x >= 0 && c->x + 40 <= 320 && c->y >= 0 && c->y + 40 <= 400);
        assert(c->w == 40 && c->h == 40);
        const uint32_t *tile = pixels + c->y * 320 + c->x;
        assert(tile[0] == 0x0000ff && tile[39] == 0xffffff);
        assert(tile[39 * 320] == 0xff0000 && tile[39 * 320 + 39] == 0x00ff00);
        ++images;
    }
    assert(images == 1);
}

int main(int argc, char **argv) {
    assert(argc == 3 || (argc == 4 && !strcmp(argv[3], "--wrong-name")));
    assert(!curl_global_init(CURL_GLOBAL_DEFAULT));
    printf("%s\n", curl_version());
    sb_view *v = sb_srvrui_create(NULL);
    sb_site *s = sb_site_create_loopback(v, (unsigned)atoi(argv[1]));
    assert(v && s);
    sb_curl *a = sb_curl_create(s, argc == 4 ? argv[2] : NULL, 2500);
    assert(a && load(s, a, "/start") == -1 && strstr(sb_site_message(s), "TLS"));
    assert(!*sb_site_path(s));
    sb_curl_destroy(a);
    if (argc == 4) goto done;

    a = sb_curl_create(s, argv[2], 2500);
    assert(a && !load(s, a, "/start"));
    assert(!strcmp(sb_site_path(s), "book/index.html") && !*sb_site_message(s));
    assert(!strcmp(sb_view_title(v), "Local HTTPS"));
    check_paint(v);
    const char *failures[][2] = {
        {"/large", "limit"}, {"/wrong-type", "content type"}, {"/loop", "Too many"},
        {"/outside", "Redirect"}, {"/cross", "Redirect"}, {"/missing", "404"},
        {"/duplicate-type", "HTTPS request"}, {"/duplicate-location", "HTTPS request"},
        {"/download", "HTTPS request"}, {"/encoded", "HTTPS request"}, {"/retry", "503"}
    };
    for (size_t i = 0; i < sizeof failures / sizeof *failures; ++i) {
        assert(load(s, a, failures[i][0]) == -1);
        assert(strstr(sb_site_message(s), failures[i][1]));
        assert(!strcmp(sb_view_title(v), "Local HTTPS") && !sb_site_can_move(s, -1));
    }
    assert(!load(s, a, "/retry") && !strcmp(sb_view_title(v), "Recovered"));
    assert(!load(s, a, NULL) && !strcmp(sb_view_title(v), "Local HTTPS"));
    assert(!load(s, a, "/cookie") && !strcmp(sb_view_title(v), "No cookie"));
    assert(sb_site_open(s, "/slow", 0) == 1);
    for (int i = 0; i < 20; ++i) {
        assert(sb_curl_pump(a) == 1);
        tick();
    }
    sb_site_cancel(s);
    assert(!sb_curl_pump(a) && !strcmp(sb_view_title(v), "No cookie"));
    assert(sb_site_open(s, "/slow", 0) == 1 && sb_curl_pump(a) == 1);
    assert(!load(s, a, "/start"));
    assert(sb_site_open(s, "/slow", 0) == 1 && sb_curl_pump(a) == 1);
    sb_curl_destroy(a);
    a = sb_curl_create(s, argv[2], 200);
    assert(a && load(s, a, "/slow") == -1 && strstr(sb_site_message(s), "timed out"));
    assert(!strcmp(sb_view_title(v), "Local HTTPS"));
    sb_curl_destroy(a);

    /* POST is a one-shot submission of the live form, followed only by a
     * 303 GET. Rejected or canceled submissions preserve the current form. */
    a = sb_curl_create(s, argv[2], 2500);
    assert(a);
    submit_form(s, a, v, "/form", "site=Cedar+Point&cover=scattered&intent=send", 0, 0);
    submit_form(s, a, v, "/form", "site=Lake+%E6%9D%B1%E4%BA%AC&cover=overcast&moon=yes&intent=send", 1, 0);
    submit_form(s, a, v, "/form-reject", "site=Lake+%E6%9D%B1%E4%BA%AC&cover=overcast&moon=yes&intent=send", 1, -1);
    assert(strstr(sb_site_message(s), "303"));
    assert(!strcmp(sb_view_field_value(v, by_id(v, "where")), "Lake \xe6\x9d\xb1\xe4\xba\xac"));
    submit_form(s, a, v, "/form-empty", "", 0, 0);
    sb_curl_destroy(a);
    a = sb_curl_create(s, argv[2], 200);
    assert(a && !load(s, a, "/form-slow") && !sb_view_layout(v, 320));
    {
        size_t button = submitter(v);
        edit_form(v);
        assert(sb_view_activate(v, button) == SB_SUBMIT_FORM && sb_site_submit(s, button, 0) == 1);
        assert(finish(a) == -1 && strstr(sb_site_message(s), "timed out"));
        assert(!strcmp(sb_site_path(s), "form-slow") && sb_view_button_label(v, button));
        assert(!strcmp(sb_view_field_value(v, by_id(v, "where")), "Lake \xe6\x9d\xb1\xe4\xba\xac"));
        assert(sb_view_selected_index(v, by_id(v, "cover")) == 2 && sb_view_checked(v, by_id(v, "moon")) == 1);
    }
    sb_curl_destroy(a);
done:
    sb_site_destroy(s);
    sb_view_destroy(v);
    curl_global_cleanup();
    return 0;
}
