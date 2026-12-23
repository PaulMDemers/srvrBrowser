#include "core/internal.h"
#include "srvrui/atlas.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char script[] = "let g=document.querySelector('#g');"
    "function clamp(){return g.classList.replace('open','clamped');}"
    "function restore(){return g.classList.replace('clamped','open');}";
static const char *text = "XXXXX XXXXXX";
static sb_view *make_page(int reference, int clamped, int natural) {
    char html[1500], width[80];
    if (reference) snprintf(width, sizeof width, "width:%dpx", clamped ? 80 : natural);
    else snprintf(width, sizeof width, "width:max-content");
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:white}.grid{display:grid;font-size:16px;line-height:16px;"
        "background:#eeeeee}.clamped{max-width:80px}a{display:block;color:#000000;background:#bbddff}</style>"
        "<div id=g class='grid %s' style='%s'><a href=target>%s</a></div>",
        clamped ? "clamped" : "open", width, text);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    return view;
}
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static int text_lines(const sb_view *view) {
    int count = 0;
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *command = &view->layout.commands[i];
        if (command->op != SB_TEXT) continue;
        bool seen = false;
        for (size_t j = 0; j < i; ++j)
            if (view->layout.commands[j].op == SB_TEXT && view->layout.commands[j].y == command->y) {
                seen = true; break;
            }
        if (!seen) ++count;
    }
    return count;
}
static void compare(sb_view *view, int clamped, int natural) {
    sb_view *ref = make_page(1, clamped, natural);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        int width = 200 * zoom, height = 60 * zoom;
        assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
        assert(!sb_view_set_zoom(ref, zoom * 100) && !sb_view_layout(ref, width));
        assert(text_lines(view) == text_lines(ref));
        assert(text_lines(view) == (clamped ? 2 : 1));
        for (int density = 1; density <= 2; ++density) {
            int stride = width * density + 3;
            size_t count = (size_t)stride * height * density;
            uint32_t *a = malloc(count * sizeof *a), *b = malloc(count * sizeof *b);
            assert(a && b);
            for (size_t i = 0; i < count; ++i) a[i] = b[i] = 0xaaaaaaaa;
            struct desk_canvas ca, cb;
            assert(!desk_canvas_init_scaled(&ca, a, width, height, stride, density));
            assert(!desk_canvas_init_scaled(&cb, b, width, height, stride, density));
            assert(!sb_srvrui_paint(view, &ca, (struct desk_rect){0,0,width,height}, 0));
            assert(!sb_srvrui_paint(ref, &cb, (struct desk_rect){0,0,width,height}, 0));
            assert(!memcmp(a, b, count * sizeof *a));
            free(a); free(b);
        }
        for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
            size_t a = sb_view_link_at(view,x,y), b = sb_view_link_at(ref,x,y);
            assert(!!a == !!b);
            if (a) assert(!strcmp(sb_view_link_href(view,a), "target"));
        }
        assert(!!sb_view_link_at(view, 1, 20 * zoom) == !!clamped);
        if (clamped) assert(sb_view_link_at(view, 1, 20 * zoom));
    }
    sb_view_destroy(ref);
}
int main(void) {
    int natural = sb_atlas_measure(16, text).width;
    assert(natural > 80 && sb_atlas_measure(16, "XXXXXX").width <= 80);
    sb_view *view = make_page(0, 0, natural);
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    compare(view, 0, natural);
    stage(realm, "clamp"); compare(view, 0, natural);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); compare(view, 1, natural);
    stage(realm, "restore"); compare(view, 1, natural);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); compare(view, 0, natural);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    puts("grid intrinsic text painting and hits passed"); return 0;
}
