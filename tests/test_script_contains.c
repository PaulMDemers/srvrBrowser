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
static void budget(void) {
    char html[4000]; size_t used = 0;
    for (int i = 0; i < 90; ++i) {
        int n = snprintf(html + used, sizeof html - used, "<span>");
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    int n = snprintf(html + used, sizeof html - used, "<span id=deep></span>");
    assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    for (int i = 0; i < 90; ++i) {
        n = snprintf(html + used, sizeof html - used, "</span>");
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    const char script[] = "let root=document.documentElement;let deep=document.getElementById('deep');"
        "function once(){return root.contains(deep);}function work(){let i=0;while(i<3){root.contains(deep);i=i+1;}return true;}"
        "function intact(){return deep!==null;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 320));
    sb_script_options options = sb_script_defaults(); options.steps = 200;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "once", SB_SCRIPT_OK, 1); call(realm, "work", SB_SCRIPT_LIMIT, 0);
    call(realm, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    const char html[] = "<div id=a><span id=b><i id=c></i></span></div><div id=sibling></div><p id=t>text</p>";
    const char script[] = "let a=document.getElementById('a');let b=document.getElementById('b');"
        "let c=document.getElementById('c');let s=document.getElementById('sibling');"
        "let t=document.getElementById('t');let r=document.documentElement;let body=document.querySelector('body');"
        "function check(){return a.parentElement===body && b.parentElement===a && c.parentElement===b && "
        "r.parentElement===null && document.parentElement===null && t.parentElement===body && t.contains(t) && a.contains(a) && a.contains(c) && "
        "!a.contains(s) && !c.contains(a) && document.contains(r) && !r.contains(document) && "
        "document.contains(document) && !a.contains(null) && !a.contains(undefined); }"
        "function invalid(){try{a.contains();}catch(e){if(e.name!=='TypeError')return false;}"
        "try{a.contains({});}catch(e){if(e.name!=='TypeError')return false;}"
        "try{a.contains(a.classList);}catch(e){if(e.name!=='TypeError')return false;}"
        "try{a.contains(document.children);}catch(e){if(e.name!=='TypeError')return false;}"
        "try{a.contains(document.querySelectorAll('div'));}catch(e){if(e.name!=='TypeError')return false;}"
        "let f=a.contains;try{f(c);}catch(e){return e.name==='TypeError';}return false;}"
        "function stage(){a.className='open';t.textContent='new';return check();}"
        "function bad(){a.className='bad';return a.contains({});}"
        "function rollback(){return a.className==='open' && t.textContent==='new' && check();}"
        "function write(){b.parentElement=a;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "check", SB_SCRIPT_OK, 1); call(realm, "invalid", SB_SCRIPT_OK, 1);
    call(realm, "stage", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "rollback", SB_SCRIPT_OK, 1); call(realm, "bad", SB_SCRIPT_TYPE, 0);
    call(realm, "rollback", SB_SCRIPT_OK, 1); call(realm, "write", SB_SCRIPT_TYPE, 0);
    const char replacement[] = "<p>replacement</p>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement))); call(realm, "check", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view); budget();
    puts("Node.contains and parentElement passed"); return 0;
}
