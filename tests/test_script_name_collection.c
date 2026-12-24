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
    assert(status == expected);
    if (truth && (result.kind != SB_SCRIPT_BOOLEAN || result.number != 1))
        fprintf(stderr, "%s: kind=%d number=%g\n", name, result.kind, result.number);
    if (truth) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void budget(void) {
    char html[20000]; size_t used = (size_t)snprintf(html, sizeof html, "<div id=p>");
    for (int i = 0; i < 600; ++i) {
        int n = snprintf(html + used, sizeof html - used, "<span name=x></span>");
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    assert(snprintf(html + used, sizeof html - used, "</div>") > 0); used += 6;
    const char script[] = "let l=document.getElementsByName('x');"
        "function count(){return l.length;}function last(){return l[599];}function intact(){return true;}";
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
    const char html[] = "<html name=root><body><div id=only-id></div><input id=in name=shared>"
        "<div id=box name=shared></div><a id=anchor name=shared href='/x'></a>"
        "<span id=last name=shared></span><div id=empty name=''></div>"
        "<div id=nullname name=null></div></body></html>";
    const char script[] = "let l=document.getElementsByName('shared');"
        "let a=document.getElementById('box');let b=document.getElementById('anchor');"
        "function initial(){return l.length===4 && l[0]===document.getElementById('in') && l[1]===a && "
        "l.item(2)===b && l[3]===document.getElementById('last') && l[4]===undefined && l.item(4)===null && "
        "document.getElementsByName('only-id').length===0 && document.getElementsByName('SHARED').length===0 && "
        "document.getElementsByName('').length===1 && document.getElementsByName('')[0]===document.getElementById('empty') && "
        "document.getElementsByName('root')[0]===document.documentElement && "
        "document.getElementsByName(null)[0]===document.getElementById('nullname');}"
        "function change(){a.className='updated';b.className='updated';return l.length===4 && l[1]===a && l[2]===b;}"
        "function persisted(){return l.length===4 && l[1]===a && l[2]===b && b.getAttribute('href')==='/x';}"
        "function missing(){try{document.getElementsByName();}catch(e){return e.name==='TypeError';}return false;}"
        "function detached(){let f=document.getElementsByName;try{f('shared');}catch(e){return e.name==='TypeError';}return false;}"
        "function itemDetached(){let f=l.item;try{f(0);}catch(e){return e.name==='TypeError';}return false;}"
        "function churn(){let i=0;while(i<80){let q=document.getElementsByName('none');i=i+1;}return l.length===4 && l[1]===a;}"
        "function named(){return l.namedItem;}function write(){l[0]=a;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    sb_script_status status = sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result);
    if (status != SB_SCRIPT_OK) fprintf(stderr, "create: %s (%s)\n", sb_script_status_name(status), result.message);
    assert(status == SB_SCRIPT_OK); sb_script_result_dispose(&result);
    call(realm, "initial", SB_SCRIPT_OK, 1); call(realm, "missing", SB_SCRIPT_OK, 1);
    call(realm, "detached", SB_SCRIPT_OK, 1); call(realm, "itemDetached", SB_SCRIPT_OK, 1);
    call(realm, "change", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "persisted", SB_SCRIPT_OK, 1);
    call(realm, "churn", SB_SCRIPT_OK, 1); call(realm, "named", SB_SCRIPT_TYPE, 0);
    call(realm, "write", SB_SCRIPT_TYPE, 0); call(realm, "persisted", SB_SCRIPT_OK, 1);
    const char replacement[] = "<p>replacement</p>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement))); call(realm, "persisted", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view); budget();
    puts("live name collection passed"); return 0;
}
