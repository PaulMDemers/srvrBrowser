#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    int width = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        if ((*p & 0xc0) != 0x80) width += 8;
    return (sb_metrics){width, size, 4};
}
static void call(sb_script_realm *realm, const char *name, sb_script_status expected) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == expected);
    sb_script_result_dispose(&result);
}
static void truth(sb_script_realm *realm, const char *name) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
typedef struct { sb_script_realm *writer; int armed, seen; } busy_state;
static int busy_poll(void *context) {
    busy_state *state = context;
    if (state->armed && !state->seen) {
        state->seen = 1;
        assert(sb_script_dom_flush(state->writer) == SB_SCRIPT_INVALID);
    }
    return 0;
}
typedef struct { int armed; unsigned polls; } cancel_state;
static int cancel_poll(void *context) {
    cancel_state *state = context;
    return state->armed && ++state->polls >= 200;
}
static unsigned dispatch_check(void *context, const sb_view *view, const sb_event *event) {
    (void)view;
    busy_state *state = context;
    if (event->type == SB_CLICK && event->phase == SB_AT_TARGET) {
        assert(sb_script_dom_flush(state->writer) == SB_SCRIPT_INVALID);
        state->seen = 1;
    }
    return 0;
}

int main(void) {
    const char html[] = "<body><div id='parent'><p id='a' class='old'>Alpha</p>"
                        "<p id='b'>Beta</p><p id='nested'><b>Nested</b></p></div>"
                        "<a href='#parent'>Link</a></body>";
    const char script[] =
        "let a=document.getElementById('a'); let b=document.getElementById('b');"
        "let parent=document.getElementById('parent'); let nested=document.getElementById('nested');"
        "function stage(){a.className='new'; a.textContent='東京';}"
        "function pending(){return a.className==='new' && a.textContent==='東京' && parent.textContent==='東京BetaNested';}"
        "function initial(){return a.className==='old' && a.textContent==='Alpha';}"
        "function changed(){return a.className==='new' && a.textContent==='東京';}"
        "function rollback(){a.className='bad'; a.textContent='discard'; missing;}"
        "function two(){a.textContent='bad'; b.textContent='bad';}"
        "function second(){b.textContent='Next';}"
        "function secondOk(){return b.textContent==='Next';}"
        "function clear(){a.textContent='';}"
        "function refill(){a.textContent='Refilled';}"
        "function filled(){return a.textContent==='Refilled';}"
        "function refillPending(){return a.textContent==='Refilled' && parent.textContent==='RefilledNextNested';}"
        "function beta(){return b.textContent==='Beta';}"
        "function literal(){a.textContent='<b>\\uD83C\\uDF19</b>'; a.className='  one  two  ';}"
        "function literalOk(){return a.textContent==='<b>🌙</b>' && a.className==='  one  two  ';}"
        "function alternateA(){a.textContent='short A';}"
        "function alternateB(){a.textContent='short B';}"
        "function stageCancel(){a.textContent='discard'; while(true){}}"
        "function writeNested(){nested.textContent='bad';}"
        "function badNumber(){a.textContent=1;}"
        "function badClass(){a.className=1;}"
        "function badNul(){a.textContent='x\\0y';}"
        "function badSurrogate(){a.className='\\uD800';}"
        "function huge(){let x=''; let i=0; while(i<300){x=x+'word '; i=i+1;} a.textContent=x;}"
        "function read(){return parent.textContent.length;}";
    sb_limits limits = sb_default_limits(); limits.commands = 64; limits.memory_bytes = 524288;
    sb_view *view = sb_view_create(measure, NULL, &limits);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    sb_script_result result;
    sb_script_realm *writer = NULL, *reader = NULL;
    cancel_state cancel = {0};
    sb_script_options writer_options = sb_script_defaults();
    writer_options.memory_bytes = 262144;
    writer_options.cancelled = cancel_poll; writer_options.context = &cancel;
    assert(sb_script_dom_create(view, script, strlen(script), &writer_options, &writer, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    busy_state busy = {.writer = writer};
    sb_script_options options = sb_script_defaults(); options.cancelled = busy_poll; options.context = &busy;
    assert(sb_script_dom_create(view, script, strlen(script), &options, &reader, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    call(writer, "stage", SB_SCRIPT_OK);
    truth(writer, "pending");
    truth(reader, "initial");
    busy.armed = 1;
    call(reader, "read", SB_SCRIPT_OK);
    assert(busy.seen);
    truth(writer, "pending");
    busy.armed = 0; busy.seen = 0;
    sb_view_set_event_handler(view, dispatch_check, &busy);
    size_t link = sb_view_focus_next(view, 0);
    assert(link && sb_view_activate(view, link) == SB_FOLLOW_LINK && busy.seen);
    sb_view_set_event_handler(view, NULL, NULL);
    truth(writer, "pending");
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    truth(reader, "changed");
    truth(reader, "beta");
    assert(!sb_view_set_zoom(view, 110));
    truth(writer, "changed");
    call(writer, "rollback", SB_SCRIPT_REFERENCE);
    truth(writer, "changed");
    call(writer, "two", SB_SCRIPT_TYPE);
    truth(writer, "changed");
    call(writer, "writeNested", SB_SCRIPT_TYPE);
    call(writer, "badNumber", SB_SCRIPT_TYPE);
    call(writer, "badClass", SB_SCRIPT_TYPE);
    call(writer, "badNul", SB_SCRIPT_TYPE);
    call(writer, "badSurrogate", SB_SCRIPT_TYPE);
    truth(reader, "changed");
    call(writer, "second", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    truth(reader, "secondOk");
    call(writer, "clear", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    call(writer, "refill", SB_SCRIPT_OK);
    truth(writer, "refillPending");
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    truth(reader, "filled");
    cancel.armed = 1; cancel.polls = 0;
    call(writer, "stageCancel", SB_SCRIPT_CANCELLED);
    cancel.armed = 0;
    truth(writer, "filled");
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    truth(reader, "filled");
    call(writer, "literal", SB_SCRIPT_OK);
    truth(writer, "literalOk");
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    truth(reader, "literalOk");
    truth(reader, "secondOk");
    for (int i = 0; i < 100; ++i) {
        call(writer, i % 2 ? "alternateA" : "alternateB", SB_SCRIPT_OK);
        assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    }
    call(writer, "refill", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    truth(reader, "filled");
    for (int i = 0; i < 3; ++i) {
        call(writer, "huge", SB_SCRIPT_OK);
        assert(sb_script_dom_flush(writer) == SB_SCRIPT_LIMIT);
        truth(reader, "filled");
        truth(writer, "filled");
    }
    sb_script_realm *plain = NULL;
    assert(sb_script_realm_create("1;", 2, NULL, &plain, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_flush(plain) == SB_SCRIPT_INVALID);
    assert(sb_script_realm_destroy(plain) == SB_SCRIPT_OK);
    assert(sb_script_dom_flush(NULL) == SB_SCRIPT_INVALID);
    const char replacement[] = "<p id='a'>Replacement</p>";
    call(writer, "stage", SB_SCRIPT_OK);
    assert(!sb_view_load_html(view, replacement, strlen(replacement)));
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_INVALID);
    assert(sb_script_realm_destroy(reader) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(writer) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    puts("script mutation tests passed");
    return 0;
}
