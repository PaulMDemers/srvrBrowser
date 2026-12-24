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
        ".card[|data-role=card]{background:red}.card[*|class~=active]{background:blue}"
        "#target[*|data-code~=Beta]{color:red}#target[|lang|=en]{width:11px}"
        "#target[*|data\\2d code^=alpha i]{height:12px}#target[|data-code$=Beta]{min-width:7px}"
        "#target[*|data-code*=ha\\20 Be]{min-height:8px}</style>"
        "<div id=card class=card data-role=card><span id=target data-code='Alpha Beta' lang=en-US></span></div>"
        "<div id=colon foo:href=x></div><a id=link href=x></a>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    const sb_style *target = &view->doc.nodes[index_of(view, "target")].style;
    assert(target->color == 0xff0000 && target->width == 11 && target->height == 12);
    assert(target->min_width == 7 && target->min_height == 8);
    const char script[] = "let card=document.getElementById('card'),n=document.getElementById('target');"
        "function checks(){return n.matches('[*|data-code]') && n.matches('[|DATA-code~=Beta]') && "
        "n.matches('[*|data-code^=alpha i]') && n.matches('[|data-code$=Beta]') && "
        "n.matches('[*|data-code*=ha\\\\20 Be]') && n.matches('[|lang|=en]') && "
        "!n.matches('[*|data-code=alpha]') && n.matches(':not([|missing])') && "
        "card.matches(':has(> [*|data-code])') && document.querySelector('[*|href]')===document.getElementById('link') && "
        "!document.getElementById('colon').matches('[*|href]');}"
        "function stage(){card.className='card active';return card.matches('[*|class~=active]') && "
        "document.querySelector('[|class~=active]')===card;}"
        "function reset(){card.className='card';return !card.matches('[*|class~=active]');}"
        "function remove(){card.removeAttribute('class');return !card.matches('[*|class]') && !card.matches('[|class]');}"
        "function badPrefix(){return n.matches('[foo|data-code]');}"
        "function badWildcard(){return n.matches('[*|*]');}"
        "function badWhitespace(){return n.matches('[ * | data-code]');}";
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check(realm, "checks", SB_SCRIPT_OK);
    check(realm, "badPrefix", SB_SCRIPT_SYNTAX);
    check(realm, "badWildcard", SB_SCRIPT_SYNTAX);
    check(realm, "badWhitespace", SB_SCRIPT_SYNTAX);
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
    check(realm, "remove", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void xhtml_case(void) {
    const char html[] = "<html xmlns='http://www.w3.org/1999/xhtml'><head>"
        "<style>div[*|data-X=foo i]{color:red}div[|data-x]{color:blue}</style></head>"
        "<body><div id='target' data-X='FOO'/></body></html>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_xhtml(view, html, strlen(html)) && !sb_view_layout(view, 80));
    assert(view->doc.nodes[index_of(view, "target")].style.color == 0xff0000);
    sb_view_destroy(view);
}

static void budget_case(void) {
    char html[2048], needle[258], actual[514];
    memset(needle, 'a', sizeof needle - 2);
    needle[sizeof needle - 2] = 'b';
    needle[sizeof needle - 1] = 0;
    memset(actual, 'a', sizeof actual - 1);
    actual[sizeof actual - 1] = 0;
    int length = snprintf(html, sizeof html, "<style>p[*|data-x*='%s']{color:red}</style>"
                         "<p data-x='%s'>Text</p>", needle, actual);
    assert(length > 0 && (size_t)length < sizeof html);
    const char original[] = "<p>Original</p>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, original, strlen(original)) && !sb_view_layout(view, 80));
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(!sb_view_load_html(view, html, (size_t)length));
    size_t cost = 10000000 - budget.remaining;
    view->style_budget = NULL;
    sb_view_destroy(view);
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, original, strlen(original)) && !sb_view_layout(view, 80));
    budget = (sb_style_budget){.remaining = cost - 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_view_load_html(view, html, (size_t)length) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    assert(strstr(sb_view_text(view), "Original"));
    view->style_budget = NULL;
    sb_view_destroy(view);
}

int main(void) {
    html_case();
    xhtml_case();
    budget_case();
    puts("attribute namespace selectors passed");
}
