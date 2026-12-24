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

static void frame(sb_view *view, size_t card, uint32_t color, int zoom, int density) {
    int scale = zoom / 100, width = 160 * scale, height = 120 * scale, stride = width * density;
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    const sb_command *fill = NULL;
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_FILL && c->node == card && c->color == color) fill = c;
    }
    assert(fill && fill->x + 30 * scale < width && fill->y + 5 * scale < height);
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    assert(pixels[(size_t)(fill->y + 5 * scale) * density * stride +
                  (fill->x + 30 * scale) * density] == color);
    free(pixels);
}

static void xhtml_case(void) {
    const char xml[] = "<html xmlns='http://www.w3.org/1999/xhtml'><head>"
        "<style>progress{color:red}progress:indeterminate{color:blue}</style></head>"
        "<body><progress id='lower' value=''/><progress id='upper' VALUE=''/><progress id='none'/></body></html>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_xhtml(view, xml, strlen(xml)) && !sb_view_layout(view, 100));
    assert(view->doc.nodes[node_id(view, "lower")].style.color == 0xff0000);
    assert(view->doc.nodes[node_id(view, "upper")].style.color == 0x0000ff);
    assert(view->doc.nodes[node_id(view, "none")].style.color == 0x0000ff);
    sb_view_destroy(view);
}

static bool cancel(void *context) {
    ++*(unsigned *)context;
    return true;
}

static void budget_case(void) {
    char html[32768];
    size_t used = (size_t)snprintf(html, sizeof html, "<button id=button form=target>Go</button><form id=target></form>");
    for (int i = 99; i >= 0; --i)
        used += (size_t)snprintf(html + used, sizeof html - used,
            "<input id=r%d type=radio form=target name='common-prefix-%03d'>", i, i);
    assert(used < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used));
    size_t target = node_id(view, "r50");
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = target};
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    sb_arena scratch = {.view = view};
    char selector[] = ":is(:default,:indeterminate)";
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
    view->error = NULL;
    unsigned polls = 0;
    budget = (sb_style_budget){.remaining = 10000000, .until_poll = 1, .cancelled = cancel, .context = &polls};
    found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, selector, &query, &found) == -1 && polls == 1);
    assert(!strcmp(sb_view_error(view), "CSS matching cancelled"));
    sb_release(&scratch);
    view->style_budget = NULL;
    sb_view_destroy(view);
}

int main(void) {
    const char html[] = "<style>body{margin:0}.card{width:40px;height:20px;background:green}"
        ".card:has(> :is(progress:indeterminate,button:default)){background:red}"
        ".card.active:has(> :is(progress:indeterminate,button:default)){background:blue}</style>"
        "<button id=external form=target>External</button><div id=card class=card><progress id=p></progress></div>"
        "<form id=target><button id=internal>Internal</button><input id=radio type=radio name=x>"
        "<input id=check type=checkbox checked><select id=s><option id=o1 selected>One</option>"
        "<option id=o2>Two</option></select></form><input id=remote type=radio name=x form=target checked>"
        "<div id=dup></div><form id=dup><input id=inner type=radio name=z></form>"
        "<input id=orphan type=radio name=z form=dup checked>";
    const char script[] = "function by(i){return document.getElementById(i);}"
        "function checks(){return by('external').matches(':is(:default,:indeterminate)') && "
        "!by('internal').matches(':is(:default,:indeterminate)') && "
        "!by('radio').matches(':is(:default,:indeterminate)') && "
        "by('check').matches(':default') && by('o1').matches(':default') && "
        "!by('o2').matches(':is(:default,:indeterminate)') && "
        "by('remote').matches(':default') && by('inner').matches(':indeterminate') && "
        "by('orphan').matches(':default') && !by('orphan').matches(':indeterminate') && "
        "by('p').matches(':indeterminate') && "
        "document.querySelector('.card:has(> :is(progress:indeterminate,button:default))')===by('card');}"
        "function changed(){return by('check').matches(':default') && !by('check').matches(':checked') && "
        "by('o1').matches(':default') && !by('o1').matches(':checked') && by('o2').matches(':checked');}";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 160));
    size_t card = node_id(view, "card"), check = node_id(view, "check"), select = node_id(view, "s");
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    truth(realm, "checks");
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, card, state == 1 ? "card active" : "card", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density)
                frame(view, card, state == 1 ? 0x0000ff : 0xff0000, zoom, density);
        truth(realm, "checks");
    }
    assert(!sb_view_activate(view, check) && !sb_view_choose(view, select, 1));
    truth(realm, "changed");
    truth(realm, "checks");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    xhtml_case();
    budget_case();
    puts("combined form selector states passed");
}
