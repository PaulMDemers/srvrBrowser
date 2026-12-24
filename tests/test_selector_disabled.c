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

static void check_bool(sb_script_realm *realm, const char *name, sb_script_status status) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == status);
    if (status == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

static void frame(sb_view *view, int active, int zoom, int density) {
    int scale = zoom / 100;
    int width = 80 * scale;
    int height = 40 * scale;
    int stride = width * density;
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels && !sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int unit = scale * density;
    assert(pixels[(size_t)5 * unit * stride + 30 * unit] == (active ? 0x0000ff : 0xff0000));
    free(pixels);
}

static void style_and_query(void) {
    const char html[] = "<style>body{margin:0}input:enabled{color:red}input:disabled{color:blue}"
        ".card{width:40px;height:20px;background:green}.card:has(> input:disabled){background:red}"
        ".card.active:has(> input:disabled){background:blue}</style>"
        "<div id=card class=card><input id=direct type=checkbox disabled></div>"
        "<fieldset id=outer disabled><div></div><legend><input id=first><fieldset id=inner>"
        "<input id=nested></fieldset><fieldset id=innerDisabled disabled>"
        "<input id=innerDisabledChild></fieldset></legend><legend><input id=second></legend>"
        "<input id=field><div><input id=deep></div><fieldset id=child><input id=childin></fieldset>"
        "<select id=pick><option id=option>one</option></select></fieldset>"
        "<select id=disabledSelect disabled><option id=optionInDisabled>one</option></select>"
        "<select id=enabledSelect><optgroup id=disabledGroup disabled><option id=optionInGroup>two</option>"
        "</optgroup><option id=freeOption>three</option></select>"
        "<input id=hidden type=hidden><input id=readonly readonly><input id=falseDisabled disabled=false>"
        "<button id=button disabled></button><div id=plain disabled></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    assert(view->doc.nodes[index_of(view, "direct")].style.color == 0x0000ff);
    assert(view->doc.nodes[index_of(view, "first")].style.color == 0xff0000);
    assert(view->doc.nodes[index_of(view, "second")].style.color == 0x0000ff);
    assert(view->doc.nodes[index_of(view, "deep")].style.color == 0x0000ff);
    const char script[] = "function by(id){return document.getElementById(id);}function checks(){"
        "return by('direct').matches(':DISABLED') && !by('direct').matches(':enabled') && "
        "by('outer').matches(':disabled') && by('first').matches(':enabled') && "
        "by('inner').matches(':enabled') && by('nested').matches(':enabled') && "
        "by('innerDisabled').matches(':disabled') && by('innerDisabledChild').matches(':disabled') && "
        "by('second').matches(':disabled') && by('field').matches(':disabled') && "
        "by('deep').matches(':disabled') && by('child').matches(':disabled') && "
        "by('childin').matches(':disabled') && by('pick').matches(':disabled') && "
        "by('option').matches(':disabled') && by('disabledSelect').matches(':disabled') && "
        "by('optionInDisabled').matches(':disabled') && by('enabledSelect').matches(':enabled') && "
        "by('disabledGroup').matches(':disabled') && by('optionInGroup').matches(':disabled') && "
        "by('freeOption').matches(':enabled') && by('hidden').matches(':enabled') && "
        "by('readonly').matches(':enabled') && by('falseDisabled').matches(':disabled') && "
        "by('button').matches(':disabled') && !by('plain').matches(':disabled') && "
        "!by('plain').matches(':enabled') && by('direct').matches(':not(:enabled)') && "
        "document.querySelector('.card:has(> input:disabled)')===by('card');}"
        "function bad(){return document.getElementById('direct').matches(':disabled()');}";
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check_bool(realm, "checks", SB_SCRIPT_OK);
    check_bool(realm, "bad", SB_SCRIPT_SYNTAX);
    size_t card = index_of(view, "card");
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, card, state == 1 ? "card active" : "card", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density) frame(view, state == 1, zoom, density);
        check_bool(realm, "checks", SB_SCRIPT_OK);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static size_t deep_page(char *html, size_t capacity, int at_leaf) {
    size_t used = (size_t)snprintf(html, capacity, "<style>input:disabled{color:red}</style><fieldset%s>",
                                   at_leaf ? "" : " disabled");
    for (int i = 0; i < 80; ++i) used += (size_t)snprintf(html + used, capacity - used, "<div>");
    used += (size_t)snprintf(html + used, capacity - used, "<input%s>", at_leaf ? " disabled" : "");
    for (int i = 0; i < 80; ++i) used += (size_t)snprintf(html + used, capacity - used, "</div>");
    used += (size_t)snprintf(html + used, capacity - used, "</fieldset>");
    assert(used < capacity);
    return used;
}

static size_t deep_cost(int at_leaf) {
    char html[4096];
    size_t used = deep_page(html, sizeof html, at_leaf);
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
    style_and_query();
    size_t near = deep_cost(1), far = deep_cost(0);
    assert(far > near + 80);
    char html[4096];
    size_t used = deep_page(html, sizeof html, 0);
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
    puts("disabled selectors passed");
}
