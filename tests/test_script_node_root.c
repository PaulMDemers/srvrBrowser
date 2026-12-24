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
int main(void) {
    const char html[] = "<div id=a><span id=b><i id=c></i></span></div><div id=sibling></div><p id=t>text</p>";
    const char script[] = "let a=document.getElementById('a');let b=document.getElementById('b');"
        "let c=document.getElementById('c');let t=document.getElementById('t');"
        "let r=document.documentElement;let body=document.querySelector('body');"
        "function check(){return document.parentNode===null && document.ownerDocument===null && document.isConnected && "
        "document.getRootNode()===document && r.parentNode===document && r.ownerDocument===document && "
        "r.isConnected && r.getRootNode()===document && body.parentNode===r && a.parentNode===body && "
        "b.parentNode===a && c.parentNode===b && c.ownerDocument===document && c.isConnected && "
        "c.getRootNode()===document;}"
        "function detached(){let f=a.getRootNode;try{f();}catch(e){return e.name==='TypeError';}return false;}"
        "function stage(){a.className='open';t.textContent='new';return check();}"
        "function bad(){a.className='bad';return a.contains({});}"
        "function rollback(){return a.className==='open' && check();}"
        "function work(){let i=0;while(i<1000){c.getRootNode();i=i+1;}return true;}"
        "function intact(){return c.isConnected && c.ownerDocument===document;}"
        "function writeParent(){b.parentNode=a;}function writeOwner(){a.ownerDocument=null;}"
        "function writeConnected(){a.isConnected=false;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "check", SB_SCRIPT_OK, 1); call(realm, "detached", SB_SCRIPT_OK, 1);
    call(realm, "stage", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "rollback", SB_SCRIPT_OK, 1); call(realm, "bad", SB_SCRIPT_TYPE, 0);
    call(realm, "rollback", SB_SCRIPT_OK, 1); call(realm, "writeParent", SB_SCRIPT_TYPE, 0);
    call(realm, "writeOwner", SB_SCRIPT_TYPE, 0); call(realm, "writeConnected", SB_SCRIPT_TYPE, 0);
    sb_script_options options = sb_script_defaults(); options.steps = 150;
    sb_script_realm *limited = NULL; sb_script_result limited_result = {0};
    const char limited_script[] = "let c=document.documentElement;function work(){let i=0;while(i<1000){c.getRootNode();i=i+1;}return true;}"
        "function intact(){return c.isConnected && c.ownerDocument===document;}";
    assert(sb_script_dom_create(view, limited_script, strlen(limited_script), &options, &limited, &limited_result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&limited_result);
    call(limited, "work", SB_SCRIPT_LIMIT, 0); call(limited, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(limited) == SB_SCRIPT_OK);
    const char replacement[] = "<p>replacement</p>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement))); call(realm, "check", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    puts("Node root and connectivity passed"); return 0;
}
