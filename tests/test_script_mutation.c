#include <srvr_browser/script_dom.h>
#include "core/internal.h"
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

static void text_elements(void) {
    const char html[] =
        "<div id=d>Block</div><p>Before <span id=s>Inline</span> after</p>"
        "<h1 id=h>Heading</h1><div id=n><span>Nested</span></div>"
        "<button><span id=buttonText>Button</span>"
        "<span id=buttonContainer><b>Nested button</b></span></button>"
        "<select><option><span id=optionText>Option</span></option></select>";
    const char script[] =
        "let d=document.getElementById('d'); let s=document.getElementById('s');"
        "let h=document.getElementById('h'); let n=document.getElementById('n');"
        "let bt=document.getElementById('buttonText'); let ot=document.getElementById('optionText');"
        "let bc=document.getElementById('buttonContainer');"
        "function block(){d.className='shown'; d.textContent='Updated block';}"
        "function blockPending(){return d.className==='shown' && d.textContent==='Updated block';}"
        "function inlineText(){s.className='emphasis'; s.textContent='Updated inline';}"
        "function inlinePending(){return s.className==='emphasis' && s.textContent==='Updated inline';}"
        "function clearBlock(){d.textContent='';}"
        "function refillBlock(){d.textContent='Refilled block';}"
        "function clearInline(){s.textContent='';}"
        "function refillInline(){s.textContent='Refilled inline';}"
        "function badTag(){h.textContent='bad';}"
        "function badClassTag(){h.className='bad';}"
        "function badButtonClass(){bt.className='bad';}"
        "function badButtonContainer(){bc.className='bad';}"
        "function badOptionClass(){ot.className='bad';}"
        "function nested(){n.textContent='bad';}"
        "function badButton(){bt.textContent='bad';}"
        "function badOption(){ot.textContent='bad';}"
        "function twoTargets(){d.textContent='bad'; s.textContent='bad'; missing;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "block", SB_SCRIPT_OK);
    truth(realm, "blockPending");
    assert(strstr(sb_view_text(view), "Block") && !strstr(sb_view_text(view), "Updated block"));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Updated block"));
    call(realm, "inlineText", SB_SCRIPT_OK);
    truth(realm, "inlinePending");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Updated inline"));
    call(realm, "clearBlock", SB_SCRIPT_OK);
    call(realm, "refillBlock", SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Updated block"));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Refilled block"));
    call(realm, "clearBlock", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "refillBlock", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Refilled block"));
    call(realm, "clearInline", SB_SCRIPT_OK);
    call(realm, "refillInline", SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Updated inline"));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Refilled inline"));
    call(realm, "clearInline", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "refillInline", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Refilled inline"));
    call(realm, "badTag", SB_SCRIPT_TYPE);
    call(realm, "badClassTag", SB_SCRIPT_TYPE);
    call(realm, "badButtonClass", SB_SCRIPT_TYPE);
    call(realm, "badButtonContainer", SB_SCRIPT_TYPE);
    call(realm, "badOptionClass", SB_SCRIPT_TYPE);
    call(realm, "nested", SB_SCRIPT_TYPE);
    call(realm, "badButton", SB_SCRIPT_TYPE);
    call(realm, "badOption", SB_SCRIPT_TYPE);
    call(realm, "twoTargets", SB_SCRIPT_REFERENCE);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Refilled block") && strstr(sb_view_text(view), "Refilled inline"));
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static size_t node_id(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}

static void class_containers(void) {
    const char html[] = "<style>.changed span{color:red}.hide span{display:none}</style>"
        "<div id=box><span id=child>Alpha</span><input id=field value=seed>"
        "<a href=target>Link</a></div><div id=empty></div>"
        "<p id=para><span>Para</span></p><span id=outer><span>Nested</span></span>";
    const char script[] =
        "let box=document.getElementById('box'); let empty=document.getElementById('empty');"
        "let para=document.getElementById('para'); let outer=document.getElementById('outer');"
        "function stage(){box.className='changed';}"
        "function pending(){return box.className==='changed' && box.textContent==='AlphaLink';}"
        "function original(){return box.className==='';}"
        "function changed(){return box.className==='changed';}"
        "function bad(){box.className='hide'; missing;}"
        "function illegalText(){box.className='hide'; box.textContent='bad';}"
        "function two(){box.className='hide'; empty.className='bad'; missing;}"
        "function hide(){box.className='hide';}"
        "function fail(){box.className='changed';}"
        "function emptyClass(){empty.className='new';}"
        "function emptyText(){empty.textContent='bad';}"
        "function pClass(){para.className='changed';}"
        "function spanClass(){outer.className='changed';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    size_t box = node_id(view, "box"), child = node_id(view, "child");
    size_t field = node_id(view, "field"), empty = node_id(view, "empty");
    assert(!sb_view_focus(view, field) && !sb_view_field_select(view, 4, 4));
    assert(!sb_view_field_insert(view, "X"));
    assert(!strcmp(sb_view_field_value(view, field), "seedX"));
    const char *text = sb_view_text(view), *alpha = strstr(text, "Alpha");
    assert(alpha && !sb_view_select(view, (size_t)(alpha-text), (size_t)(alpha-text)+5));
    uint64_t generation = view->parses;
    sb_script_realm *writer = NULL, *reader = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &writer, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &reader, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(writer, "stage", SB_SCRIPT_OK);
    truth(writer, "pending"); truth(reader, "original");
    assert(view->doc.nodes[child].style.color != 0xff0000);
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    truth(reader, "changed");
    assert(view->doc.nodes[child].style.color == 0xff0000 && view->parses == generation);
    assert(!strcmp(sb_view_field_value(view, field), "seedX") && sb_view_focused(view) == field);
    size_t selected = 0;
    assert(sb_view_selection(view, &selected) && selected == 5);
    call(writer, "bad", SB_SCRIPT_REFERENCE); truth(reader, "changed");
    call(writer, "illegalText", SB_SCRIPT_TYPE); truth(writer, "changed");
    call(writer, "two", SB_SCRIPT_REFERENCE); truth(writer, "changed");
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    assert(!strcmp(view->doc.nodes[box].classes, "changed"));
    call(writer, "hide", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    assert(!strstr(sb_view_text(view), "Alpha") && !sb_view_selection(view, &selected));
    assert(!strcmp(sb_view_field_value(view, field), "seedX"));
    call(writer, "fail", SB_SCRIPT_OK);
    size_t command_limit = view->limits.commands;
    view->limits.commands = 1;
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_LIMIT);
    view->limits.commands = command_limit;
    assert(!strcmp(view->doc.nodes[box].classes, "hide") && !strstr(sb_view_text(view), "Alpha"));
    call(writer, "emptyClass", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK && !strcmp(view->doc.nodes[empty].classes, "new"));
    call(writer, "emptyText", SB_SCRIPT_TYPE);
    call(writer, "pClass", SB_SCRIPT_OK); assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    call(writer, "spanClass", SB_SCRIPT_OK); assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(reader) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(writer) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

/* className is "" both before and after creating an empty attribute.
 * Attribute presence and CSS matching still change on the first flush. */
static void empty_class(void) {
    const char html[] =
        "<style>div{height:1px}[class]{height:2px}[CLASS='']{height:3px}"
        "[class~=open]{height:4px}</style><div id=box></div>";
    const char script[] =
        "let box=document.getElementById('box');"
        "function missing(){return !box.hasAttribute('class') && box.getAttribute('CLASS')===null;}"
        "function empty(){box.className='';return box.hasAttribute('CLASS') && box.getAttribute('class')==='';}"
        "function open(){box.className='panel open';return box.getAttribute('class')==='panel open';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    sb_script_realm *writer = NULL, *reader = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &writer, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &reader, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_view_height(view) == 1);
    truth(writer, "missing");
    truth(writer, "empty");
    truth(reader, "missing");
    size_t cap = view->limits.memory_bytes;
    view->limits.memory_bytes = view->used;
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_LIMIT);
    view->limits.memory_bytes = cap;
    truth(writer, "missing");
    assert(sb_view_height(view) == 1);
    truth(writer, "empty");
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK && sb_view_height(view) == 3);
    unsigned reflows = view->reflows;
    truth(writer, "empty");
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK && view->reflows == reflows);
    truth(writer, "open");
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK && sb_view_height(view) == 4);
    truth(writer, "empty");
    assert(sb_script_dom_flush(writer) == SB_SCRIPT_OK && sb_view_height(view) == 3);
    assert(sb_script_realm_destroy(reader) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(writer) == SB_SCRIPT_OK);
    sb_view_destroy(view);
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
        "function two(){a.textContent='bad'; b.textContent='bad'; missing;}"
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
        "function badObjectText(){a.textContent={};}"
        "function badClass(){a.className={};}"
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
    call(writer, "two", SB_SCRIPT_REFERENCE);
    truth(writer, "changed");
    call(writer, "writeNested", SB_SCRIPT_TYPE);
    call(writer, "badObjectText", SB_SCRIPT_TYPE);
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
    text_elements();
    class_containers();
    empty_class();
    puts("script mutation tests passed");
    return 0;
}
