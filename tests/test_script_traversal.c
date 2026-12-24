#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx; return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static void call(sb_script_realm *realm, const char *name, sb_script_status expected, int truth) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != expected) fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(status), result.message);
    assert(status == expected);
    if (truth) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void budget(void) {
    char html[20000]; size_t used = (size_t)snprintf(html, sizeof html, "<div id=p>");
    for (int i = 0; i < 600; ++i) {
        int n = snprintf(html + used, sizeof html - used, "x<span></span>");
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    assert(snprintf(html + used, sizeof html - used, "</div>") > 0); used += 6;
    const char script[] = "let p=document.getElementById('p');function count(){return p.childElementCount;}"
                          "function last(){return p.lastElementChild;}function intact(){return true;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 320));
    sb_script_options options = sb_script_defaults(); options.steps = 120;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "count", SB_SCRIPT_LIMIT, 0);
    call(realm, "last", SB_SCRIPT_LIMIT, 0); call(realm, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    const char html[] = "<div id=outer>start<!--comment--><span id=a>A<b id=n>N</b></span>"
        "middle<!--x--><i id=b>B</i>end<p id=p>P<div id=broken>D</div><em id=after>E</em></div>"
        "<p id=text>old</p><div id=empty>text<!--comment--></div>";
    const char script[] =
        "let o=document.getElementById('outer');let a=document.getElementById('a');"
        "let n=document.getElementById('n');let b=document.getElementById('b');"
        "let p=document.getElementById('p');let d=document.getElementById('broken');"
        "let e=document.getElementById('after');let t=document.getElementById('text');let z=document.getElementById('empty');"
        "let head=document.querySelector('head');let body=document.querySelector('body');"
        "function check(){return o.firstElementChild===a && o.lastElementChild===e && o.childElementCount===5 && "
        "a.firstElementChild===n && a.lastElementChild===n && a.childElementCount===1 && "
        "a.previousElementSibling===null && a.nextElementSibling===b && b.previousElementSibling===a && "
        "b.nextElementSibling===p && p.previousElementSibling===b && p.nextElementSibling===d && "
        "d.previousElementSibling===p && d.nextElementSibling===e && e.previousElementSibling===d && "
        "e.nextElementSibling===null && n.firstElementChild===null && n.lastElementChild===null && "
        "n.childElementCount===0 && z.firstElementChild===null && z.lastElementChild===null && "
        "z.childElementCount===0 && t.previousElementSibling===o && t.nextElementSibling===z && "
        "document.documentElement.previousElementSibling===null && document.documentElement.nextElementSibling===null && "
        "document.documentElement.firstElementChild===head && document.documentElement.lastElementChild===body && "
        "head.nextElementSibling===body && body.previousElementSibling===head;}"
        "function change(){t.textContent='';return t.firstElementChild===null && t.childElementCount===0 && check();}"
        "function write(){o.firstElementChild=a;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "check", SB_SCRIPT_OK, 1); call(realm, "change", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "check", SB_SCRIPT_OK, 1);
    call(realm, "write", SB_SCRIPT_TYPE, 0);
    const char replacement[] = "<p>replacement</p>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement))); call(realm, "check", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view); budget();
    puts("element traversal passed"); return 0;
}
