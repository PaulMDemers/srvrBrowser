#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx; return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static void call(sb_script_realm *realm, const char *name, sb_script_status expected, int truth) {
    sb_script_result result = {0}; sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != expected) fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(status), result.message);
    assert(status == expected); if (truth) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static const sb_command *fill(sb_view *view, const char *id) {
    for (size_t n = 0; n < view->doc.count; ++n)
        if (!strcmp(view->doc.nodes[n].id, id))
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL)
                    return &view->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void budget(void) {
    char html[20000]; size_t used = (size_t)snprintf(html, sizeof html, "<div id=p>");
    for (int i = 0; i < 600; ++i) {
        int n = snprintf(html + used, sizeof html - used, "x<span></span>");
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    assert(snprintf(html + used, sizeof html - used, "</div>") > 0); used += 6;
    const char script[] = "let p=document.getElementById('p');let list=p.children;"
        "function count(){return list.length;}function last(){return list[599];}function intact(){return list===p.children;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 320));
    sb_script_options options = sb_script_defaults(); options.steps = 150;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "count", SB_SCRIPT_LIMIT, 0);
    call(realm, "last", SB_SCRIPT_LIMIT, 0); call(realm, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    const char html[] = "<style>body{margin:0}.item{display:block;width:10px;height:5px;background:red}"
        ".wide{width:30px}</style><div id=p>text<!--c--><div id=a class=item><span></span></div>"
        "text<!--c--><div id=b class=item></div></div><p id=t>old</p>";
    const char script[] = "let p=document.getElementById('p');let t=document.getElementById('t');"
        "let a=document.getElementById('a');let b=document.getElementById('b');let list;let empty;"
        "function initial(){list=p.children;empty=t.children;return list===p.children && list.length===2 && "
        "list[0]===a && list['1']===b && list.item(0)===a && list.item('1')===b && "
        "list[2]===undefined && list.item(2)===null && list.item(-1)===null && "
        "empty===t.children && empty.length===0 && empty[0]===undefined && empty.item(0)===null;}"
        "function change(){let i=0;while(i<list.length){list[i].className='item wide';i=i+1;}"
        "t.textContent='';return list===p.children && list.length===2 && a.matches('.wide') && "
        "b.matches('.wide') && empty.length===0;}"
        "function persisted(){return list===p.children && list[0]===a && list[1]===b && "
        "a.matches('.wide') && b.matches('.wide') && empty===t.children && empty.length===0;}"
        "function churn(){let i=0;while(i<80){let q=document.querySelectorAll('.wide');i=i+1;}return list===p.children && list[1]===b;}"
        "function detached(){let f=list.item;try{f(0);}catch(e){return e.name==='TypeError';}return false;}"
        "function missing(){try{list.item();}catch(e){return e.name==='TypeError';}return false;}"
        "function write(){list[0]=b;}function writeName(){list.className='bad';}"
        "function conversions(){return list.item(1.9)===b && list.item(4294967296)===a && "
        "list.item(undefined)===a && list.item(4294967295)===null;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "detached", SB_SCRIPT_OK, 1); call(realm, "missing", SB_SCRIPT_OK, 1);
    call(realm, "conversions", SB_SCRIPT_OK, 1);
    assert(fill(view, "a")->w == 10 && fill(view, "b")->w == 10);
    call(realm, "change", SB_SCRIPT_OK, 1); assert(fill(view, "a")->w == 10 && fill(view, "b")->w == 10);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "persisted", SB_SCRIPT_OK, 1);
    assert(fill(view, "a")->w == 30 && fill(view, "b")->w == 30);
    call(realm, "churn", SB_SCRIPT_OK, 1); call(realm, "write", SB_SCRIPT_TYPE, 0);
    call(realm, "writeName", SB_SCRIPT_TYPE, 0); call(realm, "persisted", SB_SCRIPT_OK, 1);
    const char replacement[] = "<p>replacement</p>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement))); call(realm, "persisted", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view); budget();
    puts("live element children collection passed"); return 0;
}
