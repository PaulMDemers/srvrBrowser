#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char page[] = "<input type=checkbox id=moon>";
static const char first[] =
    "let b=document.getElementById('moon'); let i=0; let trace='';"
    "let one={}; let two={};"
    "function save(f){if(i===0) one.fn=f; else two.fn=f;"
    "b.addEventListener('click',f); i=i+1;}"
    "while(i<2) save(function(e){if(e.target!==b) throw 9; trace=trace+i;});"
    "let alias=one.fn;"
    "function distinct(){return one.fn!==two.fn;}"
    "function removeOne(){b.removeEventListener('click',alias);}"
    "function bump(){i=7;} function readTrace(){return trace;}"
    "queueMicrotask(function(){trace=trace+'M';});"
    "setTimeout(function(){trace=trace+'T';},25);";
static const char second[] =
    "let late=function(e){if(e.target!==b) throw 8; trace=trace+'N';};"
    "b.addEventListener('click',late);";

typedef struct { sb_script_realm *realm; sb_script_status status; unsigned clicks; } host;
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}
static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    host *h = context;
    if (event->phase != SB_AT_TARGET || event->type != SB_CLICK) return 0;
    assert(!strcmp(sb_view_element_id(view, event->target), "moon"));
    unsigned flags = 0;
    sb_script_result result = {0};
    h->status = sb_script_dom_dispatch_with_flags(h->realm, view, event, &flags, &result);
    if (h->status == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    ++h->clicks;
    return flags;
}
static void call(sb_script_realm *realm, const char *name, sb_script_kind kind, double number) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == kind);
    if (kind == SB_SCRIPT_BOOLEAN || kind == SB_SCRIPT_NUMBER) assert(result.number == number);
    sb_script_result_dispose(&result);
}
static void trace_is(sb_script_realm *realm, const char *expected) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, "readTrace", 9, &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_STRING && result.string_length == strlen(expected));
    for (size_t i = 0; i < result.string_length; ++i)
        assert(result.string[i] == (unsigned char)expected[i]);
    sb_script_result_dispose(&result);
}
int main(void) {
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 240));
    host h = {0};
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, first, strlen(first), NULL, &h.realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_checkpoint(h.realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    trace_is(h.realm, "M");
    call(h.realm, "distinct", SB_SCRIPT_BOOLEAN, 1);
    sb_view_set_event_handler(view, observe, &h);
    size_t target = sb_view_focus_next(view, 0);
    assert(target && !strcmp(sb_view_element_id(view, target), "moon"));
    assert(sb_view_activate(view, target) == SB_HANDLED && h.status == SB_SCRIPT_OK);
    trace_is(h.realm, "M22");
    call(h.realm, "removeOne", SB_SCRIPT_UNDEFINED, 0);
    call(h.realm, "bump", SB_SCRIPT_UNDEFINED, 0);
    assert(sb_view_activate(view, target) == SB_HANDLED && h.status == SB_SCRIPT_OK);
    trace_is(h.realm, "M227");
    assert(sb_script_realm_eval(h.realm, second, strlen(second), &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_view_activate(view, target) == SB_HANDLED && h.status == SB_SCRIPT_OK);
    trace_is(h.realm, "M2277N");
    int fired = -1;
    assert(sb_script_dom_pump(h.realm, 24, &fired, &result) == SB_SCRIPT_OK && fired == 0);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_pump(h.realm, 25, &fired, &result) == SB_SCRIPT_OK && fired == 1);
    sb_script_result_dispose(&result);
    trace_is(h.realm, "M2277NT");
    assert(h.clicks == 3);

    sb_view_set_event_handler(view, NULL, NULL);
    assert(!sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 240));
    sb_view_set_event_handler(view, observe, &h);
    target = sb_view_focus_next(view, 0);
    assert(target && sb_view_activate(view, target) == SB_HANDLED);
    assert(h.clicks == 4 && h.status == SB_SCRIPT_INVALID);
    sb_view_set_event_handler(view, NULL, NULL);
    assert(sb_script_realm_destroy(h.realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    puts("script anonymous callback tests passed");
    return 0;
}
