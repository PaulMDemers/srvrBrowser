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

static void frame(sb_view *view, size_t link, uint32_t color, int zoom, int density) {
    int scale = zoom / 100, width = 100 * scale, height = 100 * scale, stride = width * density;
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    const sb_command *text = NULL;
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_TEXT && c->link == link && c->text && !strcmp(c->text, "Go")) text = c;
    }
    assert(text);
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    assert(pixels[(size_t)(text->y + 2 * scale) * density * stride +
                  (text->x + 35 * scale) * density] == color);
    free(pixels);
}

static void owner_case(void) {
    const char html[] = "<style>button{color:blue}button:default{color:red}</style>"
        "<button id=external form=target>External</button>"
        "<form id=target><button id=internal>Internal</button></form>"
        "<form id=own><button id=disowned form=''>Disowned</button><button id=owned>Owned</button></form>"
        "<div id=duplicate></div><form id=duplicate><button id=internalDuplicate>First</button></form>"
        "<button id=invalidOwner form=duplicate>Outside</button>";
    const char *const ids[] = {"external", "internal", "disowned", "owned", "internalDuplicate", "invalidOwner"};
    const uint32_t colors[] = {0xff0000, 0x0000ff, 0x0000ff, 0xff0000, 0xff0000, 0x0000ff};
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 150));
    for (size_t i = 0; i < sizeof ids / sizeof ids[0]; ++i)
        assert(view->doc.nodes[node_id(view, ids[i])].style.color == colors[i]);
    sb_view_destroy(view);
}

static void owner_budget_case(void) {
    char html[8192];
    size_t used = (size_t)snprintf(html, sizeof html, "<button id=target form=late>Go</button>");
    for (int i = 99; i >= 0; --i)
        used += (size_t)snprintf(html + used, sizeof html - used, "<div id=item%d></div>", i);
    used += (size_t)snprintf(html + used, sizeof html - used, "<form id=late></form>");
    assert(used < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used));
    size_t target = node_id(view, "target");
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = target};
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    sb_arena scratch = {.view = view};
    char selector[] = ":default";
    size_t found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, selector, &query, &found) == 1 && found == target);
    size_t cost = 10000000 - budget.remaining;
    assert(cost > 100);
    sb_release(&scratch);
    budget = (sb_style_budget){.remaining = cost - 1, .until_poll = SB_STYLE_POLL};
    found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, selector, &query, &found) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    sb_release(&scratch);
    view->style_budget = NULL;
    sb_view_destroy(view);
}

static void budget_case(void) {
    char html[4096];
    size_t used = (size_t)snprintf(html, sizeof html, "<input id=target type=checkbox");
    for (int i = 0; i < 120; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, " a%d=x", i);
    used += (size_t)snprintf(html + used, sizeof html - used, " checked>");
    assert(used < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used));
    size_t target = node_id(view, "target");
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = target};
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    sb_arena scratch = {.view = view};
    char selector[] = ":default";
    size_t found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, selector, &query, &found) == 1 && found == target);
    size_t cost = 10000000 - budget.remaining;
    assert(cost > 120);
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
    const char html[] = "<style>body{margin:0}#check{display:block}a{display:block;width:40px;height:20px}"
        "#check:default + a{background:red}#check:checked + a{background:blue}"
        "button{color:blue}button:default{color:red}</style>"
        "<form id=form><input id=check type=checkbox checked><a id=panel href='#go'>Go</a>"
        "<button id=first disabled>First</button><button id=second>Second</button>"
        "<input id=unchecked type=checkbox><input id=radio type=radio checked>"
        "<input id=text type=text checked><select id=s><option id=o1 selected>A</option>"
        "<option id=o2 selected disabled>B</option><option id=o3>C</option></select></form>"
        "<button id=outside>Outside</button><form><input id=image type=image>"
        "<button id=afterImage>After</button></form><form><button id=invalidType type=weird>Invalid</button>"
        "<button id=afterInvalid>After</button></form>";
    const char script[] = "function by(i){return document.getElementById(i);}"
        "function defaults(){return by('check').matches(':default') && "
        "!by('unchecked').matches(':default') && by('radio').matches(':default') && "
        "!by('text').matches(':default') && by('first').matches(':default') && "
        "!by('second').matches(':default') && !by('outside').matches(':default') && "
        "by('image').matches(':default') && !by('afterImage').matches(':default') && "
        "by('invalidType').matches(':default') && !by('afterInvalid').matches(':default') && "
        "by('o1').matches(':default') && by('o2').matches(':default') && "
        "!by('o3').matches(':default') && document.querySelector('form:has(> button:default)')===by('form');}"
        "function off(){return by('check').matches(':default') && !by('check').matches(':checked');}"
        "function on(){return by('check').matches(':default') && by('check').matches(':checked');}"
        "function option(){return by('o1').matches(':default') && by('o2').matches(':default') && "
        "by('o3').matches(':checked') && !by('o3').matches(':default');}"
        "function bad(){return by('check').matches(':default()');}";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t check = node_id(view, "check"), link = node_id(view, "panel"), select = node_id(view, "s");
    assert(view->doc.nodes[node_id(view, "first")].style.color == 0xff0000);
    assert(view->doc.nodes[node_id(view, "second")].style.color == 0x0000ff);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    truth(realm, "defaults");
    for (int state = 0; state < 3; ++state) {
        if (state) assert(!sb_view_activate(view, check));
        truth(realm, state == 1 ? "off" : "on");
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density)
                frame(view, link, state == 1 ? 0xff0000 : 0x0000ff, zoom, density);
    }
    assert(!sb_view_choose(view, select, 2));
    truth(realm, "option");
    truth(realm, "defaults");
    sb_script_result bad = {0};
    assert(sb_script_realm_call(realm, "bad", 3, &bad) == SB_SCRIPT_SYNTAX);
    sb_script_result_dispose(&bad);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    budget_case();
    owner_case();
    owner_budget_case();
    puts("default selector passed");
}
