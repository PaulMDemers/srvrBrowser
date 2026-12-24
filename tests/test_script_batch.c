#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}
static void call(sb_script_realm *realm, const char *name, sb_script_status expected, int truth) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != expected || (truth && (result.kind != SB_SCRIPT_BOOLEAN || result.number != 1)))
        fprintf(stderr, "%s: status %d expected %d, kind %d value %g\n",
                name, status, expected, result.kind, result.number);
    assert(status == expected);
    if (truth) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static size_t node_id(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing node"); return 0;
}
static void batch(void) {
    const char html[] = "<style>.newA + .newB{color:red}</style>"
        "<div id=parent><div id=a class=oldA>Alpha</div><div id=b class=oldB>Beta</div></div>";
    const char script[] =
        "let a=document.getElementById('a');let b=document.getElementById('b');"
        "let parent=document.getElementById('parent');let la=a.classList;let lb=b.classList;"
        "function stage(){a.className='newA';b.classList.value='newB';a.textContent='One';b.textContent='';}"
        "function pending(){return la.contains('newA') && lb.item(0)==='newB' && "
        "a.getAttribute('class')==='newA' && b.hasAttribute('class') && parent.textContent==='One' && "
        "a.matches('.newA') && b.matches('.newA + .newB:empty') && "
        "document.querySelector('.newA + .newB:empty')===b && parent.matches(':has(.newA + .newB)');}"
        "function original(){return a.className==='oldA' && b.className==='oldB' && parent.textContent==='AlphaBeta';}"
        "function changed(){return a.className==='newA' && b.className==='newB' && parent.textContent==='One';}"
        "function noop(){a.className='newA';b.className='newB';a.textContent='One';b.textContent='';}"
        "function emptyBoth(){a.textContent='';b.textContent='';}"
        "function emptyPending(){return parent.textContent==='' && a.matches(':empty') && b.matches(':empty') && "
        "parent.matches(':has(#a:empty):has(#b:empty)');}"
        "function fail(){a.className='badA';b.className='badB';missing;}"
        "function second(){a.className='oldA';b.className='oldB';a.textContent='Alpha';b.textContent='Beta';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    size_t a = node_id(view, "a"), b = node_id(view, "b");
    sb_script_realm *writer = NULL, *reader = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &writer, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &reader, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(writer, "stage", SB_SCRIPT_OK, 0);
    call(writer, "pending", SB_SCRIPT_OK, 1);
    call(reader, "original", SB_SCRIPT_OK, 1);
    assert(!strcmp(view->doc.nodes[a].classes, "oldA") && !strcmp(view->doc.nodes[b].classes, "oldB"));
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    call(reader, "changed", SB_SCRIPT_OK, 1);
    assert(view->doc.nodes[b].style.color == 0xff0000 && strstr(sb_view_text(view), "One"));
    sb_command *commands = view->layout.commands;
    call(writer, "noop", SB_SCRIPT_OK, 0);
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK && view->layout.commands == commands);
    call(writer, "emptyBoth", SB_SCRIPT_OK, 0);
    call(writer, "emptyPending", SB_SCRIPT_OK, 1);
    call(writer, "fail", SB_SCRIPT_REFERENCE, 0);
    call(writer, "changed", SB_SCRIPT_OK, 1);
    call(writer, "second", SB_SCRIPT_OK, 0);
    size_t limit = view->limits.commands;
    view->limits.commands = 1;
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_LIMIT);
    view->limits.commands = limit;
    call(reader, "changed", SB_SCRIPT_OK, 1);
    assert(view->doc.nodes[b].style.color == 0xff0000);
    call(writer, "second", SB_SCRIPT_OK, 0);
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    call(reader, "original", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(reader) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(writer) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}
static void limit(void) {
    char html[4096] = "", script[8192] = "";
    size_t h = 0, s = 0;
    for (int i = 0; i < 33; ++i)
        h += (size_t)snprintf(html + h, sizeof html - h, "<div id=n%d>old</div>", i);
    s += (size_t)snprintf(script + s, sizeof script - s, "function many32(){");
    for (int i = 0; i < 32; ++i)
        s += (size_t)snprintf(script + s, sizeof script - s,
                             "document.getElementById('n%d').className='x';", i);
    s += (size_t)snprintf(script + s, sizeof script - s, "}function many33(){");
    for (int i = 0; i < 33; ++i)
        s += (size_t)snprintf(script + s, sizeof script - s,
                             "document.getElementById('n%d').className='y';", i);
    snprintf(script + s, sizeof script - s, "}");
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "many32", SB_SCRIPT_OK, 0);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "many33", SB_SCRIPT_LIMIT, 0);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    for (int i = 0; i < 33; ++i) {
        char id[16]; snprintf(id, sizeof id, "n%d", i);
        assert(!strcmp(view->doc.nodes[node_id(view, id)].classes, i < 32 ? "x" : ""));
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}
int main(void) { batch(); limit(); puts("batch DOM updates passed"); return 0; }
