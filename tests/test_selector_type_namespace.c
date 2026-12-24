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
        ".card:not(|*){background:red}.card.active:is(|div,div){background:blue}"
        ".card:not(|div){color:red}.card{color:blue}"
        ".card:not(|*){border:1px solid red}.card{border:2px solid blue}"
        "|div{min-width:90px}|*{min-height:90px}*|span{color:green}"
        "div:has(> |span){height:99px}</style>"
        "<div id=card class=card><span id=child></span></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    const sb_style *card = &view->doc.nodes[index_of(view, "card")].style;
    assert(card->background == 0xff0000 && card->color == 0xff0000);
    assert(card->border == 2 && card->height == 20 && !card->min_width && !card->min_height);
    assert(view->doc.nodes[index_of(view, "child")].style.color == 0x008000);
    const char script[] = "let card=document.getElementById('card'),child=document.getElementById('child');"
        "function checks(){return card.matches('*|div') && card.matches('*|*') && "
        "!card.matches('|div') && !card.matches('|*') && !card.matches('|*#card') && "
        "card.matches(':not(|*)') && card.matches(':not(|div)') && "
        "card.matches(':is(|div,div)') && !card.matches(':where(|*)') && "
        "card.matches(':not(|\\\\64 iv)') && card.matches('*|div[|class]') && "
        "!card.matches('|div[|class]') && !child.matches(':nth-child(1 of |*)') && "
        "child.matches(':nth-child(1 of *|*)') && "
        "!card.matches(':has(> |span)') && card.matches(':has(> *|span)') && "
        "document.querySelector('|div')===null && document.querySelector('|*')===null && "
        "document.querySelector('*|span')===child && child.closest('*|div')===card;}"
        "function stage(){card.className='card active';return card.matches(':is(|div,div).active');}"
        "function reset(){card.className='card';return card.matches(':not(|*)');}"
        "function badNamed(){return card.matches('foo|div');}"
        "function badSpace(){return card.matches('* | div');}"
        "function badEmpty(){return card.matches('|');}";
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check(realm, "checks", SB_SCRIPT_OK);
    check(realm, "badNamed", SB_SCRIPT_SYNTAX);
    check(realm, "badSpace", SB_SCRIPT_SYNTAX);
    check(realm, "badEmpty", SB_SCRIPT_SYNTAX);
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
        "<style>*|div{color:red}|div{color:blue}div:not(|*){width:11px}</style></head>"
        "<body><div id='target'/></body></html>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_xhtml(view, html, strlen(html)) && !sb_view_layout(view, 80));
    const sb_style *style = &view->doc.nodes[index_of(view, "target")].style;
    assert(style->color == 0xff0000 && style->width == 11);
    sb_view_destroy(view);
}

static void budget_case(void) {
    char html[4096];
    size_t used = (size_t)snprintf(html, sizeof html, "<style>div");
    for (int i = 0; i < 25; ++i) used += (size_t)snprintf(html + used, sizeof html - used, ":not(|*)");
    used += (size_t)snprintf(html + used, sizeof html - used, "{color:red}</style>");
    for (int i = 0; i < 100; ++i) used += (size_t)snprintf(html + used, sizeof html - used, "<div></div>");
    assert(used < sizeof html);
    const char original[] = "<p>Original</p>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, original, strlen(original)) && !sb_view_layout(view, 80));
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(!sb_view_load_html(view, html, used));
    size_t cost = 10000000 - budget.remaining;
    view->style_budget = NULL;
    sb_view_destroy(view);
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, original, strlen(original)) && !sb_view_layout(view, 80));
    budget = (sb_style_budget){.remaining = cost - 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_view_load_html(view, html, used) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    assert(strstr(sb_view_text(view), "Original"));
    view->style_budget = NULL;
    sb_view_destroy(view);
}

int main(void) {
    html_case();
    xhtml_case();
    budget_case();
    puts("type namespace selectors passed");
}
