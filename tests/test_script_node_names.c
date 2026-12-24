#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx; return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static void call(sb_script_realm *realm, const char *name, sb_script_status expected, int truth) {
    sb_script_result r = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &r);
    if (status != expected || (truth && (r.kind != SB_SCRIPT_BOOLEAN || r.number != 1)))
        fprintf(stderr, "%s: %s (%s), kind=%d value=%g\n", name, sb_script_status_name(status), r.message, r.kind, r.number);
    assert(status == expected);
    if (truth) assert(r.kind == SB_SCRIPT_BOOLEAN && r.number == 1);
    sb_script_result_dispose(&r);
}
static void check(int xml) {
    const char html[] = "<!doctype html><DIV id='box'><SPAN id='child'>hello</SPAN></DIV>";
    const char xhtml[] = "<html xmlns='http://www.w3.org/1999/xhtml'><head><title>x</title></head>"
        "<body><div id='box'><span id='child'>hello</span></div></body></html>";
    const char script[] = "let a=document.getElementById('box');let b=document.getElementById('child');"
        "function html(){return document.nodeType===9 && document.nodeName==='#document' && "
        "document.documentElement.nodeType===1 && document.documentElement.nodeName==='HTML' && "
        "a.localName==='div' && a.tagName==='DIV' && a.nodeName==='DIV' && a.nodeType===1 && "
        "b.localName==='span' && b.tagName==='SPAN' && b.nodeName===b.tagName;}"
        "function xml(){return document.nodeType===9 && document.nodeName==='#document' && "
        "document.documentElement.nodeName==='html' && a.localName==='div' && a.tagName==='div' && "
        "a.nodeName===a.tagName && a.nodeType===1 && b.localName==='span' && b.tagName==='span';}"
        "function change(){b.textContent='changed';a.className='changed';return a.localName==='div' && b.nodeType===1;}"
        "function writeLocal(){a.localName='x';}function writeTag(){a.tagName='x';}"
        "function writeType(){a.nodeType=3;}function writeName(){document.nodeName='x';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view);
    assert(!(xml ? sb_view_load_xhtml(view, xhtml, strlen(xhtml)) : sb_view_load_html(view, html, strlen(html))));
    assert(!sb_view_layout(view, 320));
    sb_script_realm *realm = NULL; sb_script_result r = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &r) == SB_SCRIPT_OK);
    sb_script_result_dispose(&r);
    call(realm, xml ? "xml" : "html", SB_SCRIPT_OK, 1);
    call(realm, "change", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, xml ? "xml" : "html", SB_SCRIPT_OK, 1);
    call(realm, "writeLocal", SB_SCRIPT_TYPE, 0); call(realm, "writeTag", SB_SCRIPT_TYPE, 0);
    call(realm, "writeType", SB_SCRIPT_TYPE, 0); call(realm, "writeName", SB_SCRIPT_TYPE, 0);
    call(realm, xml ? "xml" : "html", SB_SCRIPT_OK, 1);
    assert(!sb_view_load_html(view, "<p>new</p>", 10));
    call(realm, xml ? "xml" : "html", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) { check(0); check(1); puts("node names passed"); return 0; }
