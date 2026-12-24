#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static void budget_case(sb_view *view, size_t card) {
    char original[1024];
    size_t used = (size_t)snprintf(original, sizeof original, ":is(");
    for (int i = 0; i < 24; ++i)
        used += (size_t)snprintf(original + used, sizeof original - used, ".missing%d,", i);
    used += (size_t)snprintf(original + used, sizeof original - used, ".card,[bad)");
    assert(used < sizeof original);
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = card};
    char text[sizeof original];
    memcpy(text, original, used + 1);
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    sb_arena scratch = {.view = view};
    size_t found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, text, &query, &found) == 1 && found == card);
    size_t cost = 10000000 - budget.remaining;
    sb_release(&scratch);
    memcpy(text, original, used + 1);
    budget = (sb_style_budget){.remaining = cost - 1, .until_poll = SB_STYLE_POLL};
    found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, text, &query, &found) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    assert(!strcmp(view->doc.nodes[card].classes, "card"));
    sb_release(&scratch);
    view->style_budget = NULL;

    used = (size_t)snprintf(text, sizeof text, ":is(");
    for (int i = 0; i < 33; ++i)
        used += (size_t)snprintf(text + used, sizeof text - used, "%s.missing", i ? "," : "");
    assert(used < sizeof text);
    found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, text, &query, &found) == -1);
    sb_release(&scratch);
}

int main(void) {
    const char html[] = "<style>body{margin:0}.card{width:40px;height:20px;background:green}"
        ".card:is(.card,:unknown){background:red}.card.active:where(.card,:unknown){background:blue}</style>"
        "<style>div:is(.card,[bad){height:99px}</style>"
        "<div id=card class=card><span class=inside></span></div>";
    const char script[] = "let card=document.getElementById('card');"
        "function recovered(){return card.matches(':is(.card,[bad)') && "
        "card.matches(':where(.card,{bad)') && card.matches(':is(.card,(bad)') && "
        "card.matches(':is(.card,:not([bad))') && card.matches(':is(.card,[bad).absent') && "
        "card.matches(':is(.card,[x=\"unterminated)') && "
        "card.matches(':is(.card') && card.matches(':where(.card') && "
        "card.matches(':not(.absent') && card.matches(':has(.inside') && "
        "!card.matches(':is([bad,.card)') && !card.matches(':is(') && "
        "document.querySelector(':is(.card,[bad)')===card;}"
        "function badNot(){return card.matches(':not(.card,[bad)');}"
        "function badHas(){return card.matches(':has(.inside,[bad)');}"
        "function badEmpty(){return card.matches(':not(');}"
        "function stage(){card.className='card active';return card.matches(':is(.active,[bad)');}"
        "function reset(){card.className='card';return card.matches(':is(.card,[bad)');}";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check(realm, "recovered", SB_SCRIPT_OK);
    check(realm, "badNot", SB_SCRIPT_SYNTAX);
    check(realm, "badHas", SB_SCRIPT_SYNTAX);
    check(realm, "badEmpty", SB_SCRIPT_SYNTAX);
    size_t card = 0;
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, "card")) card = i;
    assert(card && view->doc.nodes[card].style.height == 20);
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
    budget_case(view, card);
    sb_view_destroy(view);
    puts("forgiving selector EOF passed");
}
