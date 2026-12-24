#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void call_true(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

/* Measure the gray card and its green child independently. The bar alone
 * can look right even when it overflows an undersized grid. */
static void frame(sb_view *view, int width, int linked, int zoom, int density) {
    int w = 320 * zoom, h = 36 * zoom, stride = w * density + 3;
    size_t count = (size_t)stride * h * density;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, w, h}, 0));
    for (int y = 0; y < h * density; ++y) {
        for (int x = 0; x < stride; ++x) {
            int dx = x / density / zoom, dy = y / density / zoom;
            uint32_t expected = 0xffffff;
            if (x >= w * density) expected = 0xaaaaaaaa;
            else if (dx < width && dy < 32) expected = dy < 16 ? 0xeeeeee : 0x008000;
            uint32_t got = pixels[(size_t)y * stride + x];
            if (got != expected)
                fprintf(stderr, "card %d zoom %d density %d at %d,%d got %x expected %x\n",
                        width, zoom, density, x, y, (unsigned)got, (unsigned)expected);
            assert(got == expected);
            if (density == 1 && x < w) {
                size_t hit = sb_view_link_at(view, x, y);
                if (linked && expected == 0x008000)
                    assert(hit && !strcmp(sb_view_link_href(view, hit), "bar"));
                else assert(!hit);
            }
        }
    }
    free(pixels);
}

static void exercise(int linked, int escaped, int zoom, int density) {
    char html[1024], script[512];
    int n = snprintf(html, sizeof html,
        "<!doctype html><style>body{margin:0;background:white}"
        ".card{display:grid;width:max-content;grid-template-columns:auto auto;"
        "grid-template-rows:16px 16px;column-gap:8px;background:#eeeeee}"
        ".a{width:40px;grid-row:1;grid-column:1}.b{width:60px;grid-row:1;grid-column:2}"
        ".bar{display:block;grid-row:2;grid-column:1 / 3;width:168px;background:green}"
        ".%s .bar{width:208px}</style>"
        "<div class=card id=g><div class=a></div><div class=b></div>%s</div>",
        escaped ? "card\\:wide" : "wide",
        linked ? "<a class=bar href=bar></a>" : "<div class=bar></div>");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, 320 * zoom));
    const char *token = escaped ? "card:wide" : "wide";
    n = snprintf(script, sizeof script,
        "let g=document.getElementById('g');let list=g.classList;"
        "function widen(){g.classList='card %s';return list.item(1)==='%s';}"
        "function index(){return list[1]==='%s';}"
        "function restore(){g.classList='card';return list.item(1)===null;}"
        "function empty(){return list[1]===undefined;}", token, token, token);
    assert(n > 0 && (size_t)n < sizeof script);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, (size_t)n, NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);

    frame(view, 168, linked, zoom, density);
    call_true(realm, "widen");
    frame(view, 168, linked, zoom, density);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    frame(view, 208, linked, zoom, density);
    call_true(realm, "index");
    call_true(realm, "restore");
    frame(view, 208, linked, zoom, density);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    frame(view, 168, linked, zoom, density);
    call_true(realm, "empty");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

int main(void) {
    for (int linked = 0; linked <= 1; ++linked)
        for (int escaped = 0; escaped <= 1; ++escaped)
            for (int zoom = 1; zoom <= 2; ++zoom)
                for (int density = 1; density <= 2; ++density)
                    exercise(linked, escaped, zoom, density);
    puts("card reflow, committed pixels and link hits passed");
    return 0;
}
