#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static void call(sb_script_realm *r, const char *name, sb_script_status expected) {
    sb_script_result out = {0};
    sb_script_status s = sb_script_realm_call(r, name, strlen(name), &out);
    if (s != expected)
        fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(s), out.message);
    assert(s == expected);
    if (expected == SB_SCRIPT_OK)
        assert(out.kind == SB_SCRIPT_BOOLEAN && out.number == 1);
    sb_script_result_dispose(&out);
}
int main(void) {
    const char html[] = "<div><span id=a class=hit></span><span id=b class=hit></span><span id=c></span></div>";
    const char script[] =
        "let a=document.getElementById('a');let b=document.getElementById('b');let c=document.getElementById('c');"
        "function change(){let list=Array.from(document.querySelectorAll('.hit'));for(const x of "
        "list){x.className='done';}"
        "return a.matches('.done') && b.matches('.done') && list.length===2 && list[0]===a;}"
        "function direct(){for(const x of document.querySelectorAll('.hit')){}return true;}"
        "function persisted(){return a.matches('.done') && b.matches('.done') && !c.matches('.done');}";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 320));
    sb_script_realm *r = NULL;
    sb_script_result out = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &r, &out) == SB_SCRIPT_OK);
    sb_script_result_dispose(&out);
    call(r, "direct", SB_SCRIPT_OK);
    call(r, "change", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(r) == SB_SCRIPT_OK);
    call(r, "persisted", SB_SCRIPT_OK);
    assert(!sb_view_load_html(v, "<p>new</p>", 10));
    call(r, "persisted", SB_SCRIPT_INVALID);
    assert(sb_script_realm_destroy(r) == SB_SCRIPT_OK);
    sb_view_destroy(v);
    puts("DOM array for-of passed");
    return 0;
}
