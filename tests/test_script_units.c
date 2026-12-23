#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char page[] = "<p id=report>Pending</p><input id=moon type=checkbox>";
static const char first[] =
    "let trace=''; let count=1;"
    "let report=document.getElementById('report');"
    "let button=document.getElementById('moon');"
    "function shared(){trace=trace+'O'; count=count+1; report.textContent='Old';}"
    "function fail(){throw 7;}"
    "function micro(){trace=trace+'m';}"
    "button.addEventListener('click',shared);"
    "button.addEventListener('click',fail);"
    "setTimeout(shared,25); queueMicrotask(micro);";
static const char second[] =
    "let between=trace;"
    "function shared(){trace=trace+'N'; count=count+10; report.textContent='New';}"
    "function readTrace(){return trace+'|'+count+'|'+between;}"
    "function failMicro(){throw 9;} queueMicrotask(failMicro);";

typedef struct {
    sb_script_realm *realm;
    sb_script_status status;
    size_t offset, source_index;
    unsigned calls;
} host;

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}
static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    host *h = context;
    if (event->phase != SB_AT_TARGET || event->type != SB_CLICK) return 0;
    assert(!strcmp(sb_view_element_id(view, event->target), "moon"));
    sb_script_result result = {0};
    h->status = sb_script_dom_dispatch(h->realm, view, event, &result);
    h->offset = result.offset;
    h->source_index = result.source_index;
    ++h->calls;
    sb_script_result_dispose(&result);
    return 0;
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
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 320));
    host h = {0};
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, first, strlen(first), NULL, &h.realm, &result) == SB_SCRIPT_OK);
    assert(h.realm);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_eval(h.realm, second, strlen(second), &result) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_checkpoint(h.realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_eval(h.realm, second, strlen(second), &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_checkpoint(h.realm, &result) == SB_SCRIPT_UNCAUGHT);
    assert(result.source_index == 1 && result.offset == (size_t)(strstr(second, "throw 9;") - second));
    sb_script_result_dispose(&result);
    trace_is(h.realm, "m|1|m");
    sb_view_set_event_handler(view, observe, &h);
    size_t target = sb_view_focus_next(view, 0);
    assert(target && !strcmp(sb_view_element_id(view, target), "moon"));
    assert(sb_view_activate(view, target) == SB_HANDLED);
    assert(h.calls == 1 && h.status == SB_SCRIPT_UNCAUGHT && h.source_index == 0 &&
           h.offset == (size_t)(strstr(first, "throw 7;") - first));
    trace_is(h.realm, "mO|2|m");
    assert(strstr(sb_view_text(view), "Pending"));
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK && strstr(sb_view_text(view), "Old"));
    int fired = -1;
    assert(sb_script_dom_pump(h.realm, 24, &fired, &result) == SB_SCRIPT_OK && fired == 0);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_pump(h.realm, 25, &fired, &result) == SB_SCRIPT_OK && fired == 1);
    sb_script_result_dispose(&result);
    trace_is(h.realm, "mOO|3|m");
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK);
    assert(sb_script_realm_call(h.realm, "shared", 6, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    trace_is(h.realm, "mOON|13|m");
    assert(strstr(sb_view_text(view), "Old"));
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK && strstr(sb_view_text(view), "New"));

    sb_view_set_event_handler(view, NULL, NULL);
    assert(!sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 320));
    assert(sb_script_realm_eval(h.realm, "1;", 2, &result) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&result);
    fired = -1;
    assert(sb_script_dom_pump(h.realm, 25, &fired, &result) == SB_SCRIPT_INVALID && fired == 0);
    sb_script_result_dispose(&result);
    assert(strstr(sb_view_text(view), "Pending"));
    assert(sb_script_realm_destroy(h.realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    puts("script unit DOM integration passed");
    return 0;
}
