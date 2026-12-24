#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t index_of(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i) {
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    }
    assert(!"missing node");
    return 0;
}

static void check(sb_script_realm *realm, const char *name, sb_script_status status) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == status);
    if (status == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

static void frame(sb_view *view, int active, int zoom, int density) {
    int scale = zoom / 100;
    int width = 80 * scale, height = 40 * scale, stride = width * density;
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels && !sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int unit = scale * density;
    assert(pixels[(size_t)5 * unit * stride + 30 * unit] == (active ? 0x0000ff : 0xff0000));
    free(pixels);
}

static void html_case(void) {
    const char html[] = "<style>body{margin:0}.card{width:40px;height:20px;background:green}"
        ".card:defined:has(> my-widget:not(:defined)){background:red}"
        ".card.active:defined:has(> my-widget:not(:defined)){background:blue}"
        "my-widget:not(:defined){color:blue}foo:defined{color:red}"
        "font-face:defined{color:green}div[is]:not(:defined){color:red}</style>"
        "<div id=card class=card><my-widget id=child></my-widget></div>"
        "<foo id=ordinary></foo><x- id=short></x-><foo-:bar id=colon></foo-:bar>"
        "<font-face id=reserved></font-face><missing-glyph id=reserved2></missing-glyph>"
        "<div id=customized is=foo></div><div id=emptyIs is=''></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    assert(view->doc.nodes[index_of(view, "card")].style.background == 0xff0000);
    assert(view->doc.nodes[index_of(view, "child")].style.color == 0x0000ff);
    assert(view->doc.nodes[index_of(view, "ordinary")].style.color == 0xff0000);
    assert(view->doc.nodes[index_of(view, "reserved")].style.color == 0x008000);
    assert(view->doc.nodes[index_of(view, "customized")].style.color == 0xff0000);
    const char script[] = "function by(id){return document.getElementById(id);}function checks(){return "
        "by('card').matches(':DEFINED') && by('card').matches(':de\\\\66 ined') && "
        "!by('child').matches(':defined') && by('child').matches(':not(:defined)') && "
        "by('ordinary').matches(':defined') && !by('short').matches(':defined') && "
        "!by('colon').matches(':defined') && by('reserved').matches(':defined') && "
        "by('reserved2').matches(':defined') && !by('customized').matches(':defined') && "
        "!by('emptyIs').matches(':defined') && by('child').matches(':is(:not(:defined),.absent)') && "
        "document.querySelector('my-widget:not(:defined)')===by('child') && "
        "by('card').matches(':has(> my-widget:not(:defined))');}"
        "function bad(){return by('card').matches(':defined()');}"
        "function stage(){let n=by('card');n.className='card active';return n.matches('.active:defined');}"
        "function reset(){let n=by('card');n.className='card';return !n.matches('.active:defined');}";
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check(realm, "checks", SB_SCRIPT_OK);
    check(realm, "bad", SB_SCRIPT_SYNTAX);
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) frame(view, 0, zoom, density);
    check(realm, "stage", SB_SCRIPT_OK);
    frame(view, 0, 100, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) frame(view, 1, zoom, density);
    check(realm, "reset", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) frame(view, 0, zoom, density);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void xhtml_case(void) {
    const char html[] = "<html xmlns='http://www.w3.org/1999/xhtml'><head>"
        "<style>div:defined{color:red}my-card:not(:defined){color:blue}"
        "font-face:defined{color:green}div[is]:not(:defined){color:blue}</style></head>"
        "<body><div id='a'/><my-card id='b'/><font-face id='c'/><div id='d' is='x-card'/></body></html>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_xhtml(view, html, strlen(html)) && !sb_view_layout(view, 80));
    assert(view->doc.nodes[index_of(view, "a")].style.color == 0xff0000);
    assert(view->doc.nodes[index_of(view, "b")].style.color == 0x0000ff);
    assert(view->doc.nodes[index_of(view, "c")].style.color == 0x008000);
    assert(view->doc.nodes[index_of(view, "d")].style.color == 0x0000ff);
    sb_view_destroy(view);
}

static size_t attribute_page(char *html, size_t capacity, int is_first) {
    size_t used = (size_t)snprintf(html, capacity, "<style>div:defined{color:red}</style><div%s",
                                   is_first ? " is=x" : "");
    for (int i = 0; i < 120; ++i) used += (size_t)snprintf(html + used, capacity - used, " a%d=x", i);
    used += (size_t)snprintf(html + used, capacity - used, "%s></div>", is_first ? "" : " is=x");
    assert(used < capacity);
    return used;
}

static size_t attribute_cost(int is_first) {
    char html[4096];
    size_t used = attribute_page(html, sizeof html, is_first);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view);
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(!sb_view_load_html(view, html, used));
    size_t cost = 10000000 - budget.remaining;
    view->style_budget = NULL;
    sb_view_destroy(view);
    return cost;
}

int main(void) {
    html_case();
    xhtml_case();
    size_t near = attribute_cost(1), far = attribute_cost(0);
    assert(far > near + 100);
    char html[4096];
    size_t used = attribute_page(html, sizeof html, 0);
    sb_view *view = sb_srvrui_create(NULL);
    const char original[] = "<p>Original</p>";
    assert(view && !sb_view_load_html(view, original, strlen(original)) && !sb_view_layout(view, 80));
    sb_style_budget budget = {.remaining = far - 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_view_load_html(view, html, used) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    assert(strstr(sb_view_text(view), "Original"));
    view->style_budget = NULL;
    sb_view_destroy(view);
    puts("defined selector passed");
}
