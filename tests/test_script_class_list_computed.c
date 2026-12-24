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
static const char html[] = "<div id=a class=start></div><div id=b></div><button id=control></button>"
                           "<a id=link href=safe class=old></a>";
static const char script[] = "let a=document.getElementById('a');let b=document.getElementById('b');"
    "let control=document.getElementById('control');let list=a.classList;let key='val'+'ue';let n='length';let touched=0;"
    "function initial(){return list[key]==='start' && list[n]===1 && list[0]==='start' && b.classList[key]==='';}"
    "function stage(){list[key]='hot hot ready';b.classList[key]=null;return list[key]==='hot hot ready' && "
    "list[n]===2 && list[1]==='ready' && a.className==='hot hot ready' && a.matches('.hot') && "
    "b.className==='null' && b.classList[key]==='null';}"
    "function persisted(){return list[key]==='hot hot ready' && b.classList[key]==='null';}"
    "function change(){list[key]+=' next';return list[key]==='hot hot ready next' && list[n]===3;}"
    "function bad(){list[key]='temporary';list[key]='bad\\0token';}"
    "function indexWrite(){list[0]='bad';}function lengthWrite(){list[n]=2;}"
    "function protectedRead(){return list['__proto__'];}"
    "function controlWrite(){control.classList[key]='bad';}"
    "function datasetWrite(){a.dataset[key]='bad';}"
    "function collectionWrite(){document.querySelectorAll('div')[0]=a;}"
    "function anchor(){let link=document.getElementById('link');link.classList[key]='new';"
    "return link.classList[key]==='new' && link.getAttribute('href')==='safe';}"
    "function anchorRead(){let link=document.getElementById('link');"
    "return link.classList[key]==='new' && link.getAttribute('href')==='safe';}"
    "function work(){list[key]='temporary';touched=1;while(true){let x=list[key];}}"
    "function intact(){return touched===1 && list[key]==='hot hot ready';}";
static sb_view *page(void) {
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    return view;
}
int main(void) {
    sb_script_options options = sb_script_defaults(); options.steps = 500; options.memory_bytes = 65536;
    sb_view *view = page(); sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "initial", SB_SCRIPT_OK); call(realm, "stage", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "persisted", SB_SCRIPT_OK); call(realm, "bad", SB_SCRIPT_TYPE); call(realm, "persisted", SB_SCRIPT_OK);
    call(realm, "indexWrite", SB_SCRIPT_TYPE); call(realm, "lengthWrite", SB_SCRIPT_TYPE);
    call(realm, "protectedRead", SB_SCRIPT_TYPE); call(realm, "controlWrite", SB_SCRIPT_TYPE);
    call(realm, "datasetWrite", SB_SCRIPT_TYPE); call(realm, "collectionWrite", SB_SCRIPT_TYPE);
    for (int i=0;i<10;++i) { call(realm, "work", SB_SCRIPT_LIMIT); call(realm, "intact", SB_SCRIPT_OK); }
    call(realm, "change", SB_SCRIPT_OK); call(realm, "anchor", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "anchorRead", SB_SCRIPT_OK);
    assert(!sb_view_load_html(view, "<p>new</p>", 10)); call(realm, "initial", SB_SCRIPT_INVALID);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    cancellation state = {0}; options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    view = page();
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "stage", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    state.armed = 1; call(realm, "work", SB_SCRIPT_CANCELLED); state.armed = 0; call(realm, "intact", SB_SCRIPT_OK);
    call(realm, "change", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    puts("computed classList value passed");
}
