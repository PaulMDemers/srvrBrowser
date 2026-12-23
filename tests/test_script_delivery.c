#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char page[] = "<p id=report>Pending</p><input id=moon type=checkbox>";
static const char source[] =
    "let p=document.getElementById('report');"
    "let button=document.getElementById('moon');"
    "let count=0; let halt=false; let order=0;"
    "function job(){order=order*10+2;}"
    "function first(){order=1; queueMicrotask(job); count=count+1; throw 7;}"
    "function second(){if(order===12) order=123; else order=999; count=count+10; p.textContent=halt?'Discarded':'Changed';"
    "if(halt) while(true) {}}"
    "function third(){order=order*10+4; count=count+100;}"
    "function enable(){halt=true;} function disable(){halt=false;}"
    "function readCount(){return count;} function readOrder(){return order;}"
    "button.addEventListener('click',first);"
    "button.addEventListener('click',second);"
    "button.addEventListener('click',third);";

typedef struct {
    sb_script_realm *realm;
    sb_view *other;
    const sb_view *view;
    const sb_event *event;
    sb_script_result *active;
    sb_script_status status;
    size_t offset;
    unsigned callbacks, reentries;
} host;

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}
static int poll(void *context) {
    host *h = context;
    if (h->active && !h->reentries) {
        sb_script_result before = *h->active;
        ++h->reentries;
        assert(sb_script_dom_dispatch(h->realm, h->view, h->event, h->active) == SB_SCRIPT_INVALID);
        assert(h->active->kind == before.kind && h->active->steps == before.steps &&
               h->active->offset == before.offset && h->active->message == before.message &&
               h->active->string == before.string);
    }
    return 0;
}
static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    host *h = context;
    if (event->phase != SB_AT_TARGET || event->type != SB_CLICK) return 0;
    assert(!strcmp(sb_view_element_id(view, event->target), "moon"));
    sb_script_result checkpoint = {0};
    assert(sb_script_dom_checkpoint(h->realm, &checkpoint) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&checkpoint);
    sb_script_result foreign = {0};
    assert(sb_script_dom_dispatch(h->realm, h->other, event, &foreign) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&foreign);
    sb_script_result result = {0};
    h->view = view;
    h->event = event;
    h->active = &result;
    h->status = sb_script_dom_dispatch(h->realm, view, event, &result);
    h->active = NULL;
    h->offset = result.offset;
    ++h->callbacks;
    sb_script_result_dispose(&result);
    return 0;
}
static sb_view *make_view(void) {
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 320));
    return view;
}
static double call(sb_script_realm *realm, const char *name, sb_script_kind kind) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == kind);
    double value = result.number;
    sb_script_result_dispose(&result);
    return value;
}

int main(void) {
    sb_view *view = make_view(), *other = make_view();
    host h = {.other = other};
    sb_script_options options = sb_script_defaults();
    options.steps = 5000;
    options.cancelled = poll;
    options.context = &h;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, source, strlen(source), &options, &h.realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    sb_view_set_event_handler(view, observe, &h);
    size_t target = sb_view_focus_next(view, 0);
    assert(target && !strcmp(sb_view_element_id(view, target), "moon"));
    size_t throw_offset = (size_t)(strstr(source, "throw 7;") - source);

    assert(sb_view_activate(view, target) == SB_HANDLED);
    assert(h.callbacks == 1 && h.reentries == 1 && h.status == SB_SCRIPT_UNCAUGHT && h.offset == throw_offset);
    assert(call(h.realm, "readCount", SB_SCRIPT_NUMBER) == 111);
    assert(call(h.realm, "readOrder", SB_SCRIPT_NUMBER) == 1234);
    assert(strstr(sb_view_text(view), "Pending"));
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK && strstr(sb_view_text(view), "Changed"));

    (void)call(h.realm, "enable", SB_SCRIPT_UNDEFINED);
    assert(sb_view_activate(view, target) == SB_HANDLED);
    assert(h.callbacks == 2 && h.status == SB_SCRIPT_LIMIT);
    assert(call(h.realm, "readCount", SB_SCRIPT_NUMBER) == 122);
    assert(call(h.realm, "readOrder", SB_SCRIPT_NUMBER) == 123);
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Changed") && !strstr(sb_view_text(view), "Discarded"));

    (void)call(h.realm, "disable", SB_SCRIPT_UNDEFINED);
    assert(sb_view_activate(view, target) == SB_HANDLED);
    assert(h.callbacks == 3 && h.status == SB_SCRIPT_UNCAUGHT && h.offset == throw_offset);
    assert(call(h.realm, "readCount", SB_SCRIPT_NUMBER) == 233);
    assert(call(h.realm, "readOrder", SB_SCRIPT_NUMBER) == 1234);
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK && strstr(sb_view_text(view), "Changed"));
    sb_view_set_event_handler(view, NULL, NULL);
    assert(sb_script_realm_destroy(h.realm) == SB_SCRIPT_OK);
    sb_view_destroy(other);
    sb_view_destroy(view);
    puts("script listener delivery passed");
    return 0;
}
