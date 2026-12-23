#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char html[] =
    "<style>body{margin:0;background:white}"
    ".host{display:flex;width:80px;height:20px;background:#dddddd}"
    "a,.trigger{display:block;width:20px;height:16px}"
    ".before{background:#aa0000}.trigger{background:#cccccc}.after{background:#660099}"
    ".host:has(> .trigger.active){background:#008800}"
    ".before:has(+ .trigger.active){background:#0000aa}"
    "</style><div class=host><a class=before href=one></a><!-- boundary -->"
    "<div id=trigger class=trigger><span></span></div><a class=after href=two></a></div>";
static const char script[] =
    "let trigger=document.getElementById('trigger');"
    "function activate(){trigger.className='trigger active';return trigger.className==='trigger active';}"
    "function reset(){trigger.className='trigger';return trigger.className==='trigger';}"
    "function initial(){return trigger.className==='trigger';}";

static void call_true(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

/* Expected rectangles are independent of the renderer's layout commands. */
static void check(sb_view *view, int active, int zoom, int scale) {
    int width = 90 * zoom, height = 24 * zoom;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    int stride = width * scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / scale / zoom, dy = y / scale / zoom;
        uint32_t expected = 0xffffff;
        if (x >= width * scale) expected = 0xaaaaaaaa;
        else if (dx < 80 && dy < 20) {
            expected = active ? 0x008800 : 0xdddddd;
            if (dy < 16 && dx < 20) expected = active ? 0x0000aa : 0xaa0000;
            else if (dy < 16 && dx < 40) expected = 0xcccccc;
            else if (dy < 16 && dx < 60) expected = 0x660099;
        }
        assert(pixels[(size_t)y * stride + x] == expected);
    }
    size_t first = sb_view_link_at(view, 5 * zoom, 5 * zoom);
    size_t second = sb_view_link_at(view, 45 * zoom, 5 * zoom);
    assert(first && second && !strcmp(sb_view_link_href(view, first), "one") &&
           !strcmp(sb_view_link_href(view, second), "two"));
    assert(!sb_view_link_at(view, 25 * zoom, 5 * zoom));
    assert(!sb_view_link_at(view, 65 * zoom, 5 * zoom));
    assert(!sb_view_link_at(view, 5 * zoom, 18 * zoom));
    free(pixels);
}

int main(void) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 90));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int scale = 1; scale <= 2; ++scale) check(view, 0, 1, scale);
    size_t first = sb_view_link_at(view, 5, 5), second = sb_view_link_at(view, 45, 5);
    call_true(realm, "activate");
    check(view, 0, 1, 1); /* The committed document is still unchanged. */
    size_t command_limit = view->limits.commands;
    view->limits.commands = 1;
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_LIMIT);
    view->limits.commands = command_limit;
    call_true(realm, "initial");
    for (int scale = 1; scale <= 2; ++scale) check(view, 0, 1, scale);
    call_true(realm, "activate");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, 1, zoom, scale);
    assert(sb_view_link_at(view, 10, 10) == first && sb_view_link_at(view, 90, 10) == second);
    call_true(realm, "reset");
    check(view, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    for (int scale = 1; scale <= 2; ++scale) check(view, 0, 1, scale);
    assert(sb_view_link_at(view, 5, 5) == first && sb_view_link_at(view, 45, 5) == second);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    puts("scripted :has selector paint passed");
    return 0;
}
