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
    char html[32768];
    size_t used = (size_t)snprintf(html, sizeof html, "<form id=f>");
    for (int i = 120; i >= 0; --i)
        used += (size_t)snprintf(html + used, sizeof html - used,
            "<input id=r%d type=radio name='long-common-prefix-%03d'>", i, i);
    used += (size_t)snprintf(html + used, sizeof html - used, "</form>");
    assert(used < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used));
    size_t target = node_id(view, "r60");
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = target};
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    sb_arena scratch = {.view = view};
    char selector[] = ":indeterminate";
    size_t found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, selector, &query, &found) == 1 && found == target);
    size_t cost = 10000000 - budget.remaining;
    assert(cost > 500);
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
    const char html[] = "<style>body{margin:0}.card{width:40px;height:20px;background:green}"
        ".card:has(> progress:indeterminate){background:red}"
        ".card.active:has(> progress:indeterminate){background:blue}"
        "input:indeterminate{color:red}input:not(:indeterminate){color:blue}</style>"
        "<div id=card class=card><progress id=p></progress></div>"
        "<form id=f><input id=a type=radio name=x><input id=b type=radio name=x>"
        "<input id=c type=radio name=y checked><input id=d type=radio name=y>"
        "<input id=e type=radio><input id=g type=radio checked><input id=h type=checkbox>"
        "<input id=upper type=radio name=X></form>"
        "<form id=f2><input id=other type=radio name=y></form>"
        "<input id=outside type=radio name=y checked><input id=remote type=radio name=x form=f checked>"
        "<progress id=q value=0></progress><progress id=r value=bad></progress>"
        "<progress id=empty value=''></progress><div id=plain></div>"
        "<input id=checkedBox type=checkbox checked><div id=dup></div>"
        "<form id=dup><input id=dupInside type=radio name=z></form>"
        "<input id=dupOutside type=radio name=z form=dup checked>";
    const char script[] = "function by(i){return document.getElementById(i);}"
        "function checks(){return !by('a').matches(':indeterminate') && !by('b').matches(':indeterminate') && "
        "!by('c').matches(':indeterminate') && !by('d').matches(':indeterminate') && "
        "by('e').matches(':INDETERMINATE') && !by('g').matches(':indeterminate') && "
        "!by('h').matches(':indeterminate') && by('upper').matches(':indeterminate') && "
        "by('other').matches(':indeterminate') && !by('outside').matches(':indeterminate') && "
        "!by('remote').matches(':indeterminate') && by('p').matches(':indeterminate') && "
        "!by('q').matches(':indeterminate') && !by('r').matches(':indeterminate') && "
        "!by('empty').matches(':indeterminate') && !by('plain').matches(':indeterminate') && "
        "!by('checkedBox').matches(':indeterminate') && by('dupInside').matches(':indeterminate') && "
        "!by('dupOutside').matches(':indeterminate') && "
        "document.querySelector('.card:has(> progress:indeterminate)')===by('card');}"
        "function bad(){return by('p').matches(':indeterminate()');}";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    size_t card = node_id(view, "card");
    assert(view->doc.nodes[card].style.background == 0xff0000);
    assert(view->doc.nodes[node_id(view, "e")].style.color == 0xff0000);
    assert(view->doc.nodes[node_id(view, "a")].style.color == 0x0000ff);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    truth(realm, "checks");
    assert(sb_script_realm_call(realm, "bad", 3, &result) == SB_SCRIPT_SYNTAX);
    sb_script_result_dispose(&result);
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, card, state == 1 ? "card active" : "card", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density)
                frame(view, state == 1 ? 0x0000ff : 0xff0000, zoom, density);
        truth(realm, "checks");
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    budget_case();
    puts("indeterminate selector passed");
}
