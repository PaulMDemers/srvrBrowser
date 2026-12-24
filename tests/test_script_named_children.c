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
    char html[20000]; size_t used = (size_t)snprintf(html, sizeof html, "<div id=p>");
    for (int i = 0; i < 600; ++i) {
        int n = snprintf(html + used, sizeof html - used, "<span name=x></span>");
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    assert(snprintf(html + used, sizeof html - used, "</div>") > 0); used += 6;
    const char script[] = "let list=document.getElementById('p').children;"
        "function scan(){return list.namedItem('missing');}function intact(){return true;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 320));
    sb_script_options options = sb_script_defaults(); options.steps = 150;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "scan", SB_SCRIPT_LIMIT, 0); call(realm, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    const char html[] = "<!doctype html><html id=root><body><div id=p>text<!--c-->"
        "<div id=first name=x></div><div id=x name=y></div><div id=y name=x></div>"
        "<div id=only name=z></div><a id=other name=z></a><div id=unicode name='雪'></div>"
        "<div id=nullName name=null></div><div id=seven name=7></div>"
        "<div id=duplicate></div><div id=duplicate></div><div id=proto name=__proto__></div></div></body></html>";
    const char script[] = "let p=document.getElementById('p');let l=p.children;let root=document.documentElement;"
        "function documentCheck(){return document.children===document.children && document.children.length===1 && "
        "document.children[0]===root && document.children.item(0)===root && document.children[1]===undefined && "
        "document.children.item(1)===null && document.firstElementChild===root && "
        "document.lastElementChild===root && document.childElementCount===1 && "
        "document.children.namedItem('root')===root && document.children.namedItem('missing')===null;}"
        /* The DOM Standard chooses the first tree-order ID or name match. Chrome 159
         * instead prefers later ID matches in these two cases. */
        "function names(){return l===p.children && l.namedItem('x')===document.getElementById('first') && "
        "l.namedItem('y')===document.getElementById('x') && l.namedItem('z')===document.getElementById('only') && "
        "l.namedItem('雪')===document.getElementById('unicode') && l.namedItem('X')===null && "
        "l.namedItem('')===null && l.namedItem('missing')===null && l.namedItem(undefined)===null && "
        "l.namedItem('duplicate')===l[8] && l[8]!==l[9] && "
        "l.namedItem('__proto__')===document.getElementById('proto') && "
        "l.namedItem(null)===document.getElementById('nullName') && l.namedItem(7)===document.getElementById('seven');}"
        "function namedKey(){return l['x'];}function detached(){let f=l.namedItem;try{f('x');}catch(e){return e.name==='TypeError';}return false;}"
        "function missing(){try{l.namedItem();}catch(e){return e.name==='TypeError';}return false;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "documentCheck", SB_SCRIPT_OK, 1);
    call(realm, "names", SB_SCRIPT_OK, 1); call(realm, "detached", SB_SCRIPT_OK, 1); call(realm, "missing", SB_SCRIPT_OK, 1);
    call(realm, "namedKey", SB_SCRIPT_TYPE, 0); call(realm, "names", SB_SCRIPT_OK, 1);
    const char replacement[] = "<p>replacement</p>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement))); call(realm, "documentCheck", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view); budget();
    puts("named children and document traversal passed"); return 0;
}
