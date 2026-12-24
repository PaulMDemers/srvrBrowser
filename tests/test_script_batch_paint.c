#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define CSS "<style>body{margin:0;background:white}div{height:10px}a{display:block;height:10px;background:inherit}" \
    ".a0{width:20px;background:#cc0000}.a1{width:40px;background:#0000cc}" \
    ".b0{width:12px;background:#00aa00}.b1{width:24px;background:#cccc00}" \
    ".a1 a,.b0 a{display:none}</style>"
static const char initial[] = CSS "<div id=a class=a0><a href=first></a></div>"
                                  "<div id=b class=b0><a href=second></a></div>";
static const char updated[] = CSS "<div id=a class=a1><a href=first></a></div>"
                                  "<div id=b class=b1><a href=second></a></div>";
static const char script[] =
    "let a=document.getElementById('a');let b=document.getElementById('b');"
    "let la=a.classList;let lb=b.classList;"
    "function change(){a.className='a1';b.className='b1';}"
    "function restore(){a.className='a0';b.className='b0';}"
    "function savedInitial(){return la.item(0)==='a0' && lb.item(0)==='b0';}"
    "function savedChanged(){return la.item(0)==='a1' && lb.item(0)==='b1';}";
static void call(sb_script_realm *realm, const char *name, sb_script_status expected, int truth) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != expected || (truth && (result.kind != SB_SCRIPT_BOOLEAN || result.number != 1)))
        fprintf(stderr, "%s: status %d expected %d, kind %d, value %g\n",
                name, status, expected, result.kind, result.number);
    assert(status == expected);
    if (truth) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static sb_view *page(const char *html) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    return view;
}
static void compare(sb_view *view, sb_view *reference, int updated_frame, int zoom, int density) {
    enum { WIDTH = 100, HEIGHT = 30, MAX_STRIDE = 403, MAX_ROWS = 120 };
    uint32_t actual[MAX_STRIDE * MAX_ROWS], expected[MAX_STRIDE * MAX_ROWS];
    int width = WIDTH * zoom, height = HEIGHT * zoom, stride = width * density + 3;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    assert(!sb_view_set_zoom(reference, zoom * 100) && !sb_view_layout(reference, width));
    size_t count = (size_t)stride * height * density;
    assert(count <= sizeof actual / sizeof actual[0]);
    for (size_t i = 0; i < count; ++i) actual[i] = expected[i] = 0xaaaaaaaa;
    struct desk_canvas a, b;
    assert(!desk_canvas_init_scaled(&a, actual, width, height, stride, density));
    assert(!desk_canvas_init_scaled(&b, expected, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &a, a.clip, 0));
    assert(!sb_srvrui_paint(reference, &b, b.clip, 0));
    assert(!memcmp(actual, expected, count * sizeof actual[0]));
    int scaled = zoom * density;
    assert(actual[5 * scaled * stride + 5 * scaled] == (updated_frame ? 0x0000cc : 0xcc0000));
    assert(actual[15 * scaled * stride + 5 * scaled] == (updated_frame ? 0xcccc00 : 0x00aa00));
    assert(actual[5 * scaled * stride + 30 * scaled] == (updated_frame ? 0x0000cc : 0xffffff));
    assert(actual[15 * scaled * stride + 18 * scaled] == (updated_frame ? 0xcccc00 : 0xffffff));
    size_t first = sb_view_link_at(view, 5 * zoom, 5 * zoom);
    size_t second = sb_view_link_at(view, 5 * zoom, 15 * zoom);
    if (updated_frame) {
        assert(!first && second && !strcmp(sb_view_link_href(view, second), "second"));
        assert(sb_view_link_at(view, 18 * zoom, 15 * zoom) == second);
        assert(!sb_view_link_at(view, 24 * zoom, 15 * zoom));
    } else {
        assert(first && !strcmp(sb_view_link_href(view, first), "first") && !second);
        assert(sb_view_link_at(view, 19 * zoom, 5 * zoom) == first);
        assert(!sb_view_link_at(view, 20 * zoom, 5 * zoom));
    }
}
static void all(sb_view *view, sb_view *reference, int updated_frame) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int density = 1; density <= 2; ++density) compare(view, reference, updated_frame, zoom, density);
}
int main(void) {
    sb_view *view = page(initial), *before = page(initial), *after = page(updated);
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all(view, before, 0);
    call(realm, "change", SB_SCRIPT_OK, 0); call(realm, "savedChanged", SB_SCRIPT_OK, 1);
    all(view, before, 0);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, after, 1);
    call(realm, "restore", SB_SCRIPT_OK, 0); call(realm, "savedInitial", SB_SCRIPT_OK, 1);
    size_t limit = view->limits.commands;
    view->limits.commands = 1;
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_LIMIT);
    view->limits.commands = limit;
    call(realm, "savedChanged", SB_SCRIPT_OK, 1); all(view, after, 1);
    call(realm, "restore", SB_SCRIPT_OK, 0);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all(view, before, 0);
    call(realm, "change", SB_SCRIPT_OK, 0);
    size_t input_limit = view->limits.input_bytes;
    view->limits.input_bytes = 1;
    assert(sb_view_load_html(view, initial, strlen(initial)) == -1);
    view->limits.input_bytes = input_limit;
    call(realm, "savedChanged", SB_SCRIPT_OK, 1); all(view, before, 0);
    assert(!sb_view_load_html(view, initial, strlen(initial)));
    call(realm, "savedChanged", SB_SCRIPT_INVALID, 0);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_INVALID);
    all(view, before, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(after); sb_view_destroy(before); sb_view_destroy(view);
    puts("batch DOM paint, hits and reload passed"); return 0;
}
