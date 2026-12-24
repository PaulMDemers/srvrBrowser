#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void check(sb_script_realm *realm, const char *name, sb_script_status expected) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == expected);
    if (expected == SB_SCRIPT_OK)
        assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

static void budget_case(sb_view *view, size_t node) {
    char text[2048];
    size_t used = (size_t)snprintf(text, sizeof text, ":is(");
    for (int i = 0; i < 24; ++i)
        used += (size_t)snprintf(text + used, sizeof text - used, ".missing%d/**/,", i);
    used += (size_t)snprintf(text + used, sizeof text - used, ".foo/**/.bar)");
    assert(used < sizeof text);
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = node};
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    sb_arena scratch = {.view = view};
    size_t found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, text, &query, &found) == 1 && found == node);
    size_t cost = 10000000 - budget.remaining;
    sb_release(&scratch);
    budget = (sb_style_budget){.remaining = cost - 1, .until_poll = SB_STYLE_POLL};
    found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, text, &query, &found) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    sb_release(&scratch);
    view->style_budget = NULL;

    used = (size_t)snprintf(text, sizeof text, ":is(");
    for (int i = 0; i < 33; ++i)
        used += (size_t)snprintf(text + used, sizeof text - used, "%s.missing/**/", i ? "," : "");
    assert(used < sizeof text);
    found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, text, &query, &found) == -1);
    sb_release(&scratch);
}

int main(void) {
    const char html[] = "<style>body{margin:0}/**/.foo/**/.bar{color:red;background:/**/blue}"
        ".foo/**/ .bar{color:green}di/**/v{color:purple}"
        "@media/**/ screen and (min-width: 1px){.foo/**/.bar{width:40px}}"
        ".quoted[data-x='a/**/b']{height:20px}</style>"
        "<div id=a lang=en class='foo bar quoted' data-x='a/**/b'><span id=b class=bar></span></div>";
    const char script[] = "let a=document.getElementById('a');"
        "function matches(){return a.matches('.foo/**/.bar') && "
        "!a.matches('.foo/**/ .bar') && !a.matches('.foo /**/.bar') && "
        "a.matches('./**/foo:/**/is(.bar)') && a.matches('[data-x/**/=\"a/**/b\"]') && "
        "a.matches(':is(.foo/**/.bar)') && a.matches(':is(.foo/*,)}*/.bar)') && a.matches('/**/.foo/**/') && "
        "a.matches(':lang(/**/en/**/)') && a.matches(':nth-child(/**/1/**/)') && "
        "document.querySelector('.foo/**/.bar')===a;}"
        "function badType(){return a.matches('div/**/span');}"
        "function badIdent(){return a.matches('.fo/**/o');}"
        "function badHash(){return a.matches('#/**/a');}"
        "function badFunction(){return a.matches(':is/**/(.foo)');}"
        "function badAttr(){return a.matches('[data-/**/x]');}";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    size_t a = 0, b = 0;
    for (size_t i = 0; i < view->doc.count; ++i) {
        if (!strcmp(view->doc.nodes[i].id, "a")) a = i;
        if (!strcmp(view->doc.nodes[i].id, "b")) b = i;
    }
    assert(a && b);
    assert(view->doc.nodes[a].style.color == 0xff0000);
    assert(view->doc.nodes[a].style.background == 0x0000ff);
    assert(view->doc.nodes[a].style.width == 40 && view->doc.nodes[a].style.height == 20);
    assert(view->doc.nodes[b].style.color == 0x008000);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check(realm, "matches", SB_SCRIPT_OK);
    check(realm, "badType", SB_SCRIPT_SYNTAX);
    check(realm, "badIdent", SB_SCRIPT_SYNTAX);
    check(realm, "badHash", SB_SCRIPT_SYNTAX);
    check(realm, "badFunction", SB_SCRIPT_SYNTAX);
    check(realm, "badAttr", SB_SCRIPT_SYNTAX);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    budget_case(view, a);
    sb_view_destroy(view);
    puts("selector comments passed");
}
