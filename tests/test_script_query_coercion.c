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
static int cancel_poll(void *context) {
    cancellation *state = context;
    return state->armed && ++state->polls >= 120;
}
static const char html[] = "<div id=42><null id=selector><true id=true></true><false id=false></false>"
                           "<undefined id=undefined></undefined><nan id=NaN></nan></null></div><div id=null></div><div id=-3></div>";
static const char script[] = "let a=document.getElementById('42');let s=document.getElementById('selector');let touched=0;"
    "function ids(){return document.getElementById(42)===a && document.getElementById(true).id==='true' && "
    "document.getElementById(null).id==='null' && document.getElementById(undefined).id==='undefined' && "
    "document.getElementById(false).id==='false' && document.getElementById(-3).id==='-3' && "
    "document.getElementById(NaN).id==='NaN' && document.getElementById(0)===null;}"
    "function selectors(){return document.querySelector(null)===s && s.matches(null) && s.closest(null)===s && "
    "a.querySelector(true).id==='true' && a.querySelectorAll(false).length===1 && "
    "a.querySelector(undefined).id==='undefined' && document.querySelector(NaN).id==='NaN' && document.querySelectorAll(null)[0]===s;}"
    "function syntax(){let n=0;try{document.querySelector(42);}catch(e){if(e.name==='SyntaxError')n++;}"
    "try{a.querySelectorAll(42);}catch(e){if(e.name==='SyntaxError')n++;}"
    "try{s.matches(42);}catch(e){if(e.name==='SyntaxError')n++;}"
    "try{s.closest(42);}catch(e){if(e.name==='SyntaxError')n++;}return n===4;}"
    "function noarg(){try{document.getElementById();}catch(e){return e.name==='TypeError';}return false;}"
    "function badReceiver(){let f=document.getElementById;try{f(42);}catch(e){return e.name==='TypeError';}return false;}"
    "function stage(){a.className='wide';return document.getElementById(42).matches('.wide') && "
    "document.querySelector(null).closest('.wide')===a;}"
    "function after(){return document.getElementById(42).className==='wide' && document.querySelector(null)===s;}"
    "function bad(){a.className='bad';return document.querySelector(42);}"
    "function unsupported(){a.className='bad';return document.getElementById({});}"
    "function unsupportedSelector(){a.className='bad';return document.querySelector({});}"
    "function work(){a.className='bad';touched=1;while(true){document.getElementById(42);document.querySelector(null);}}"
    "function intact(){return touched===1 && a.className==='wide';}";
static sb_view *page(void) {
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    return view;
}
int main(void) {
    sb_view *view = page();
    sb_script_options options = sb_script_defaults(); options.steps = 2000; options.memory_bytes = 65536;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "ids", SB_SCRIPT_OK); call(realm, "selectors", SB_SCRIPT_OK);
    call(realm, "syntax", SB_SCRIPT_OK); call(realm, "noarg", SB_SCRIPT_OK); call(realm, "badReceiver", SB_SCRIPT_OK);
    call(realm, "stage", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "bad", SB_SCRIPT_SYNTAX); call(realm, "after", SB_SCRIPT_OK);
    call(realm, "unsupported", SB_SCRIPT_TYPE); call(realm, "after", SB_SCRIPT_OK);
    call(realm, "unsupportedSelector", SB_SCRIPT_TYPE); call(realm, "after", SB_SCRIPT_OK);
    for (int i = 0; i < 10; ++i) { call(realm, "work", SB_SCRIPT_LIMIT); call(realm, "intact", SB_SCRIPT_OK); }
    assert(!sb_view_load_html(view, "<p>new</p>", 10)); call(realm, "after", SB_SCRIPT_INVALID);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    cancellation state = {0}; options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    view = page();
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "stage", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    state.armed = 1; call(realm, "work", SB_SCRIPT_CANCELLED); state.armed = 0;
    call(realm, "intact", SB_SCRIPT_OK); call(realm, "after", SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    puts("DOM query primitive conversion passed");
}
