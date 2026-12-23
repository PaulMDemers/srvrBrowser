#include "deferred.h"
#include "local.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    sb_script_realm *realm;
    unsigned submitted, prevented;
} host;

static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    host *h = context;
    if (event->phase != SB_AT_TARGET) return 0;
    sb_script_result result;
    unsigned flags = 0;
    assert(sb_script_dom_dispatch_with_flags(h->realm, view, event, &flags, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    if (event->type == SB_SUBMIT) {
        ++h->submitted;
        if (flags & SB_PREVENT_DEFAULT) ++h->prevented;
    } else assert(!flags);
    return flags;
}

enum { WIDTH = 400, HEIGHT = 300 };
static const struct desk_rect frame = {0, 0, WIDTH, HEIGHT};

static void snapshot(sb_view *view, unsigned background, const char *path) {
    static uint32_t pixels[WIDTH * HEIGHT];
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH, HEIGHT, WIDTH, 1));
    assert(!sb_srvrui_paint(view, &canvas, frame, 0));
    FILE *out = path ? fopen(path, "wb") : NULL;
    if (path) assert(out && fprintf(out, "P6\n%d %d\n255\n", WIDTH, HEIGHT) > 0);
    size_t colored = 0;
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i) {
        uint32_t rgb = pixels[i];
        if (rgb == background) ++colored;
        if (out) {
            unsigned char bytes[] = {(unsigned char)(rgb >> 16), (unsigned char)(rgb >> 8),
                                     (unsigned char)rgb};
            assert(fwrite(bytes, 1, 3, out) == 3);
        }
    }
    if (out) assert(!fclose(out));
    assert(colored > WIDTH);
}

static int activate(sb_view *view, size_t node) {
    int x, y, w, h;
    assert(!sb_view_control_box(view, node, &x, &y, &w, &h));
    size_t hit = sb_srvrui_target_at(view, frame, 0, x + w / 2, y + h / 2);
    assert(hit == node);
    return sb_view_activate(view, hit);
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 5);
    int root = local_open_root(argv[1]);
    host h = {0};
    sb_view *view = sb_srvrui_create(NULL);
    sb_script_result result;
    assert(root >= 0 && view);
    assert(sb_script_local_load(view, root, "script-submit.html", WIDTH, NULL,
                                &h.realm, &result) == SB_SCRIPT_OK && h.realm);
    sb_script_result_dispose(&result);
    local_close_root(root);
    sb_view_set_event_handler(view, observe, &h);
    size_t box = sb_view_focus_next(view, 0), button = sb_view_focus_next(view, 0);
    assert(box && button && !sb_view_checked(view, box) && sb_view_button_label(view, button));
    assert(strstr(sb_view_text(view), "Pending"));
    snapshot(view, 0xd9e8db, argc == 5 ? argv[2] : NULL);

    assert(activate(view, button) == SB_HANDLED && h.submitted == 1 && h.prevented == 1);
    assert(strstr(sb_view_text(view), "Pending"));
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK);
    assert(!strstr(sb_view_text(view), "Pending") && strstr(sb_view_text(view), "Confirm observation"));
    snapshot(view, 0x8c3928, argc == 5 ? argv[3] : NULL);

    assert(activate(view, box) == SB_HANDLED && sb_view_checked(view, box) == 1);
    assert(activate(view, button) == SB_SUBMIT_FORM && h.submitted == 2 && h.prevented == 1);
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Ready to record") && !strstr(sb_view_text(view), "Confirm observation"));
    snapshot(view, 0x246b4a, argc == 5 ? argv[4] : NULL);
    sb_form_data data;
    char body[128];
    assert(!sb_view_encode_form(view, button, &data, body, sizeof body));
    assert(data.post && !strcmp(data.action, "/observations") &&
           !strcmp(body, "moon=yes&action=record") && data.length == strlen(body));
    printf("Offline preview for %s with body %s\n", data.action, body);
    sb_view_set_event_handler(view, NULL, NULL);
    assert(sb_script_realm_destroy(h.realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    return 0;
}
