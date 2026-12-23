#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char html[] =
    "<style>body{margin:0;background:white}"
    "#box{display:grid;width:120px;height:64px;background:#dddddd;gap:4px;"
    "grid:20px 1fr/40px 1fr}"
    "#box.active{grid-template:minmax(38px,1fr) 1fr / minmax(70px,1fr) 1fr;"
    "grid:10px / bogus;grid:bogus / 10px}"
    "a{display:block}.a{background:#223344}.b{background:#6688aa}"
    ".c{background:#aa44cc}.d{background:#ff4400}</style>"
    "<div id=box class=tile><a class=a href=a></a><a class=b href=b></a>"
    "<a class=c href=c></a><a class=d href=d></a></div>";
static const char script[] =
    "let box=document.getElementById('box');let tokens=box.classList;"
    "function change(){tokens.add('active');return box.matches('#box.active');}"
    "function restore(){box.classList.remove('active');return !tokens.contains('active');}"
    "function initial(){return box.className==='tile'&&!tokens.contains('active');}";

static void call(sb_script_realm *realm, const char *function) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, function, strlen(function), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number);
    sb_script_result_dispose(&result);
}

static void check(sb_view *v, int active, int zoom, int scale) {
    const uint32_t colors[] = {0x223344, 0x6688aa, 0xaa44cc, 0xff4400};
    const char *targets[] = {"a", "b", "c", "d"};
    int width = 128 * zoom, height = 70 * zoom, stride = width * scale + 3;
    int left = active ? 70 : 40, top = active ? 38 : 20;
    assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, width));
    size_t count = (size_t)height * scale * stride;
    uint32_t *pixels = malloc(count * sizeof *pixels);
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0,0,width,height}, 0));
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / scale / zoom, dy = y / scale / zoom;
        int col = dx < left ? 0 : dx < left + 4 ? -1 : 1;
        int row = dy < top ? 0 : dy < top + 4 ? -1 : 1;
        uint32_t color = 0xffffff;
        const char *target = NULL;
        if (x >= width * scale) color = 0xaaaaaaaa;
        else if (dx < 120 && dy < 64) {
            color = 0xdddddd;
            if (row >= 0 && col >= 0) {
                color = colors[2 * row + col];
                target = targets[2 * row + col];
            }
        }
        assert(pixels[(size_t)y * stride + x] == color);
        if (scale == 1 && x < width) {
            size_t hit = sb_view_link_at(v, x, y);
            if (target) assert(hit && !strcmp(sb_view_link_href(v, hit), target));
            else assert(!hit);
        }
    }
    free(pixels);
}

static void all_scales(sb_view *v, int active) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(v, active, zoom, scale);
}

int main(void) {
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 128));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all_scales(v, 0);
    call(realm, "change");
    check(v, 0, 1, 1);
    size_t limit = v->limits.commands;
    v->limits.commands = 1;
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_LIMIT);
    v->limits.commands = limit;
    call(realm, "initial");
    all_scales(v, 0);
    call(realm, "change");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all_scales(v, 1);
    call(realm, "restore");
    check(v, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all_scales(v, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
    puts("grid shorthand paint and hit testing passed");
    return 0;
}
