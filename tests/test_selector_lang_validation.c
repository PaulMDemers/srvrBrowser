#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t node_id(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}

static void truth(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

static void frame(sb_view *view, uint32_t color, int zoom, int density) {
    int scale = zoom / 100, width = 80 * scale, height = 40 * scale, stride = width * density;
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    assert(pixels[(size_t)5 * scale * density * stride + 30 * scale * density] == color);
    free(pixels);
}

static void budget_case(void) {
    char html[2048];
    size_t used = (size_t)snprintf(html, sizeof html, "<div id=target lang='en");
    for (int i = 0; i < 256; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "-a");
    used += (size_t)snprintf(html + used, sizeof html - used, "'></div>");
    assert(used < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used));
    size_t target = node_id(view, "target");
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = target};
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    sb_arena scratch = {.view = view};
    char selector[] = ":lang(en)";
    size_t found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, selector, &query, &found) == 1 && found == target);
    size_t cost = 10000000 - budget.remaining;
    assert(cost >= 9);
    sb_release(&scratch);
    budget = (sb_style_budget){.remaining = cost - 1, .until_poll = SB_STYLE_POLL};
    found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, selector, &query, &found) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    sb_release(&scratch);
    view->style_budget = NULL;
    sb_view_destroy(view);
}

int main(void) {
    const char html[] = "<style>body{margin:0}.card{width:40px;height:20px;background:red}"
        ".card:lang(en){background:blue}.card.active{background:green}"
        ".card.active:lang(en){background:blue}</style><div lang=en>"
        "<div lang='en-US '><div id=card class=card></div></div>"
        "<p id=valid lang='EN-us'></p><p id=bad lang='en--US'></p><p id=short lang='en-'></p>"
        "<p id=space lang='en-US '></p><p id=long lang='en-123456789'></p>"
        "<p id=empty lang=''></p><p id=unicode lang='é'></p><p id=digit lang='123'></p>"
        "<p id=other lang='qq-abc-12345678'></p><p id=htmlxml xml:lang='fr'></p></div>";
    const char script[] = "function by(i){return document.getElementById(i);}"
        "function checks(){return !by('card').matches(':lang(en)') && "
        "by('valid').matches(':lang(en)') && by('valid').matches(':lang(EN-us)') && "
        "!by('bad').matches(':lang(en)') && !by('bad').matches(':lang(en--US)') && "
        "!by('short').matches(':lang(en)') && !by('space').matches(':lang(en)') && "
        "!by('long').matches(':lang(en)') && !by('empty').matches(':lang(en)') && "
        "!by('unicode').matches(':lang(é)') && !by('digit').matches(':lang(\\\\31 23)') && "
        "by('other').matches(':lang(qq)') && by('htmlxml').matches(':lang(en)') && "
        "document.querySelector('#card:lang(en)')===null;}";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    size_t card = node_id(view, "card");
    assert(view->doc.nodes[card].style.background == 0xff0000);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    sb_script_status status = sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result);
    if (status != SB_SCRIPT_OK) fprintf(stderr, "script %d at %zu: %s\n", status, result.offset, result.message);
    assert(status == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    truth(realm, "checks");
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, card, state == 1 ? "card active" : "card", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density)
                frame(view, state == 1 ? 0x008000 : 0xff0000, zoom, density);
        truth(realm, "checks");
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    budget_case();
    puts("language validation passed");
}
