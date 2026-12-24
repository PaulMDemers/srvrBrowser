#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text)*5, size, 0};
}
static void call(sb_script_realm *realm, const char *name, sb_script_status expected) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != expected || (status == SB_SCRIPT_OK &&
        (result.kind != SB_SCRIPT_BOOLEAN || result.number != 1)))
        fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(status), result.message);
    assert(status == expected);
    if (status == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
typedef struct { int armed; unsigned polls; } cancellation;
static int cancelled(void *context) {
    cancellation *state = context;
    return state->armed && ++state->polls >= 150;
}
static void limits(void) {
    char html[12000];
    size_t used = (size_t)snprintf(html, sizeof html, "<div id=a");
    for (int i = 0; i < 250; ++i) {
        int n = snprintf(html+used, sizeof html-used, " data-x%d=v", i);
        assert(n > 0 && (size_t)n < sizeof html-used); used += (size_t)n;
    }
    int n = snprintf(html+used, sizeof html-used, "></div>");
    assert(n > 0 && (size_t)n < sizeof html-used); used += (size_t)n;
    const char script[] = "let a=document.getElementById('a');function work(){return !a.hasAttributeNS(null,'missing');}"
                          "function intact(){return a.getAttributeNS(null,'id')==='a';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 100));
    sb_script_options options = sb_script_defaults(); options.steps = 150;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "work", SB_SCRIPT_LIMIT); call(realm, "intact", SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    cancellation cancel = {0}; options = sb_script_defaults(); options.cancelled = cancelled; options.context = &cancel;
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    cancel.armed = 1; call(realm, "work", SB_SCRIPT_CANCELLED); cancel.armed = 0;
    call(realm, "intact", SB_SCRIPT_OK); call(realm, "work", SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
static void xml(void) {
    const char html[] = "<html xmlns='http://www.w3.org/1999/xhtml'><head><title>x</title></head>"
                        "<body><div id='a' class='yes' CLASS='upper' data-color='blue'/></body></html>";
    const char script[] = "let a=document.getElementById('a');let root=document.documentElement;"
        "let ns='http://www.w3.org/2000/xmlns/';"
        "function check(){return root.getAttributeNS(ns,'xmlns')==='http://www.w3.org/1999/xhtml' && "
        "root.hasAttributeNS(ns,'xmlns') && root.getAttributeNS(null,'xmlns')===null && "
        "a.getAttributeNS(null,'class')==='yes' && a.getAttributeNS(null,'CLASS')==='upper' && "
        "a.getAttributeNS(null,'data-color')==='blue' && !a.hasAttributeNS(ns,'class');}"
        "function remove(){a.removeAttribute('class');return !a.hasAttributeNS(null,'class') && a.getAttributeNS(null,'CLASS')==='upper';}"
        "function add(){a.className='new';return a.getAttributeNS(null,'class')==='new' && a.getAttributeNS(null,'CLASS')==='upper';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_xhtml(view, html, strlen(html)) && !sb_view_layout(view, 100));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "check", SB_SCRIPT_OK);
    call(realm, "remove", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "add", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    const char html[] = "<div id=a CLASS=wide data-color=blue xmlns=ordinary x:y=colon></div>";
    const char script[] = "let a=document.getElementById('a');let ns='http://www.w3.org/2000/xmlns/';"
        "function initial(){return a.getAttributeNS(null,'class')==='wide' && a.getAttributeNS('','class')==='wide' && "
        "a.getAttributeNS(undefined,'class')==='wide' && a.getAttributeNS(null,'CLASS')===null && "
        "a.hasAttributeNS(null,'data-color') && a.getAttributeNS(null,'x:y')==='colon' && "
        "a.getAttributeNS(null,'xmlns')==='ordinary' && a.getAttributeNS(ns,'xmlns')===null && "
        "a.getAttributeNS(false,'class')===null && !a.hasAttributeNS('urn:other','class');}"
        "function stage(){a.removeAttribute('class');return !a.hasAttributeNS(null,'class') && a.getAttributeNS(null,'class')===null;}"
        "function add(){a.className='chosen';return a.hasAttributeNS(null,'class') && a.getAttributeNS(null,'class')==='chosen';}"
        "function fail(){a.className='bad';a.setAttribute('href','no');}"
        "function unchanged(){return a.getAttributeNS(null,'class')==='chosen';}"
        "function missing(){try{a.getAttributeNS(null);}catch(e){return e.name==='TypeError';}return false;}"
        "function detached(){let f=a.hasAttributeNS;try{f(null,'class');}catch(e){return e.name==='TypeError';}return false;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "initial", SB_SCRIPT_OK); call(realm, "missing", SB_SCRIPT_OK); call(realm, "detached", SB_SCRIPT_OK);
    call(realm, "stage", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "add", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "fail", SB_SCRIPT_TYPE); call(realm, "unchanged", SB_SCRIPT_OK);
    assert(!sb_view_load_html(view, "<p>new</p>", 10)); call(realm, "unchanged", SB_SCRIPT_INVALID);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    xml(); limits(); puts("namespace attribute reads passed");
}
