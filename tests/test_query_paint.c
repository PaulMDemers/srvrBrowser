#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char html[] =
    "<style>body{margin:0;background:white}"
    ".panel{display:flex;width:90px;height:20px;background:#eeeeee}"
    ".panel.active{width:100px;flex-direction:row-reverse;gap:10px}"
    "a{display:block;width:20px;height:16px}"
    ".one{background:#aa0000}.two{background:#0000aa}.three{background:#008800}"
    "</style><div class=panel id=panel><a class='item one' href=one></a>"
    "<a class='item two' href=two><span class=needle></span></a>"
    "<a class='item three' href=three></a></div>";
static const char script[] =
    "function activate(){"
    "let host=document.querySelector(':scope > body > .panel');"
    "let second=host.querySelector(':scope > .item:nth-child(2 of .item)');"
    "if (!second || !second.matches(':scope:nth-child(2 of .item)')) return false;"
    "let leaf=second.querySelector(':scope > .needle');"
    "if (!leaf || host.querySelector(':scope > .needle')!==null) return false;"
    "let parent=leaf.closest('.panel:has(> .item .needle)');"
    "if (parent!==host || !host.matches(':has(> .item .needle)')) return false;"
    "parent.className='panel active'; return parent.className==='panel active';}"
    "function reset(){"
    "let host=document.querySelector('.panel:has(> .item .needle)');"
    "host.className='panel';return host.className==='panel';}";

static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

/* Independent CSS-pixel rectangles for each state; compare every physical
 * pixel and test link targets at each rectangle and in the gaps. */
static void check(sb_view *view, int active, int zoom, int scale) {
    int width = 110 * zoom, height = 24 * zoom;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    int stride = width * scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int positions[] = {active ? 80 : 0, active ? 50 : 20, active ? 20 : 40};
    const uint32_t colors[] = {0xaa0000, 0x0000aa, 0x008800};
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / scale / zoom, dy = y / scale / zoom;
        uint32_t expected = 0xffffff;
        if (x >= width * scale) expected = 0xaaaaaaaa;
        else if (dy < 20 && dx < (active ? 100 : 90)) {
            expected = 0xeeeeee;
            for (int i = 0; i < 3; ++i)
                if (dy < 16 && dx >= positions[i] && dx < positions[i] + 20)
                    expected = colors[i];
        }
        assert(pixels[(size_t)y * stride + x] == expected);
    }
    const char *href[] = {"one", "two", "three"};
    for (int i = 0; i < 3; ++i) {
        size_t hit = sb_view_link_at(view, (positions[i] + 5) * zoom, 5 * zoom);
        assert(hit && !strcmp(sb_view_link_href(view, hit), href[i]));
    }
    assert(!sb_view_link_at(view, (active ? 5 : 65) * zoom, 5 * zoom));
    assert(!sb_view_link_at(view, 5 * zoom, 18 * zoom));
    free(pixels);
}

int main(void) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 110));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int scale = 1; scale <= 2; ++scale) check(view, 0, 1, scale);
    size_t first = sb_view_link_at(view, 5, 5), second = sb_view_link_at(view, 25, 5);
    stage(realm, "activate");
    check(view, 0, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, 1, zoom, scale);
    assert(sb_view_link_at(view, 170, 10) == first && sb_view_link_at(view, 110, 10) == second);
    stage(realm, "reset");
    check(view, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    for (int scale = 1; scale <= 2; ++scale) check(view, 0, 1, scale);
    assert(sb_view_link_at(view, 5, 5) == first && sb_view_link_at(view, 25, 5) == second);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    puts("query selector scripted reflow pixels passed");
    return 0;
}
