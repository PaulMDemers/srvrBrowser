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
typedef struct {
    sb_script_realm *realm;
    unsigned count, flags[12];
    sb_script_status statuses[12];
    sb_event_type types[12];
} observer;
static unsigned forward(void *context, const sb_view *view, const sb_event *event) {
    observer *state = context;
    if (event->phase != SB_AT_TARGET) return 0;
    assert(state->count < 12);
    unsigned flags = 0;
    sb_script_result result;
    sb_event copy = *event;
    assert(sb_script_dom_dispatch_with_flags(state->realm, view, &copy, &flags, &result) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_dispatch_with_flags(state->realm, view, event, NULL, &result) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_dispatch_with_flags(state->realm, view, event, &flags, NULL) == SB_SCRIPT_INVALID);
    flags = 0;
    sb_script_status status = sb_script_dom_dispatch_with_flags(state->realm, view, event, &flags, &result);
    if (status == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    state->types[state->count] = event->type;
    state->statuses[state->count] = status;
    state->flags[state->count++] = flags;
    return flags;
}
static void truth(sb_script_realm *realm, const char *name) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

typedef struct { sb_script_realm *realm; size_t calls; } churn_state;
static unsigned churn_forward(void *context, const sb_view *view, const sb_event *event) {
    churn_state *state = context;
    if (event->phase != SB_AT_TARGET || event->type != SB_CLICK) return 0;
    unsigned flags = 0;
    sb_script_result result;
    assert(sb_script_dom_dispatch_with_flags(state->realm, view, event, &flags, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_UNDEFINED && flags == SB_PREVENT_DEFAULT && result.steps <= 1200);
    sb_script_result_dispose(&result);
    ++state->calls;
    return flags;
}
static void event_churn(void) {
    const char html[] = "<input id=x type=checkbox>";
    const char script[] =
        "let x=document.getElementById('x'); let prev=null; let current=null;"
        "function a(e){if(e.target!==x||e.currentTarget!==x||!e.target.checked) throw 1;"
        "if(prev!==null && (prev===e||prev.currentTarget!==null||!prev.defaultPrevented)) throw 2;"
        "current=e; e.preventDefault();}"
        "function b(e){if(e!==current||e.currentTarget!==x||e.target!==x||!e.defaultPrevented) throw 3; prev=e;}"
        "x.addEventListener('click',a); x.addEventListener('click',b);";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 240));
    sb_script_options options = sb_script_defaults(); options.steps = 1200;
    sb_script_result result;
    churn_state state = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &state.realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    sb_view_set_event_handler(view, churn_forward, &state);
    size_t target = sb_view_focus_next(view, 0);
    assert(target);
    for (size_t i = 0; i < 1000; ++i)
        assert(sb_view_activate(view, target) == SB_HANDLED && !sb_view_checked(view, target));
    assert(state.calls == 1000);
    sb_view_set_event_handler(view, NULL, NULL);
    assert(sb_script_realm_destroy(state.realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void event_roots(void) {
    static const char html[] = "<input id=box type=checkbox>";
    static const char script[] =
        "let box=document.getElementById('box'); let saved=null; let seen=0;"
        "function churn(){let i=0; while(i<1024){let x={}; x.self=x; i=i+1;}}"
        "function first(e){if(saved!==null||e.target!==box||e.currentTarget!==box) throw 1;"
        "queueMicrotask(churn);}"
        "function second(e){if(e.target!==box||e.currentTarget!==box||e.defaultPrevented) throw 2;"
        "seen=seen+1; saved=e;}"
        "function checkSaved(){return saved!==null && saved.target===box && saved.currentTarget===null;}"
        "function drop(){saved=null; churn(); return 0;}"
        "function release(){saved.preventDefault(drop());}"
        "function checkReleased(){return saved===null && seen===1;}"
        "function checkSecond(){return saved!==null && saved.target===box && "
        "saved.currentTarget===null && !saved.defaultPrevented && seen===2;}"
        "box.addEventListener('click',first); box.addEventListener('click',second);";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 240));
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    observer state = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &state.realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    sb_view_set_event_handler(view, forward, &state);
    size_t target = sb_view_focus_next(view, 0);
    assert(target);
    /* Neither listener roots the first event while churn's microtask runs. */
    assert(sb_view_activate(view, target) == SB_HANDLED && sb_view_checked(view, target) == 1);
    truth(state.realm, "checkSaved");
    /* drop clears the last saved reference before allocating cycles. The
     * pending preventDefault receiver must remain rooted until its call. */
    assert(sb_script_realm_call(state.realm, "release", 7, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    truth(state.realm, "checkReleased");
    assert(sb_view_activate(view, target) == SB_HANDLED && sb_view_checked(view, target) == 0);
    assert(state.count == 6);
    for (unsigned i = 0; i < state.count; ++i)
        assert(state.statuses[i] == SB_SCRIPT_OK && state.flags[i] == 0);
    truth(state.realm, "checkSecond");
    sb_view_set_event_handler(view, NULL, NULL);
    assert(sb_script_realm_destroy(state.realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

int main(void) {
    const char html[] = "<body><input id='check' type='checkbox'></body>";
    const char script[] =
        "let box=document.getElementById('check'); let first=null; let second=null;"
        "let current=null; let count=0; let valid=true; let jobs=0; let inputs=0; let changes=0;"
        "function job(){valid=valid && current.currentTarget===box && current.target===box; jobs=jobs+1; if(count===4) current.preventDefault();}"
        "function click(e){count=count+1; current=e;"
        "valid=valid && e.type==='click' && e.cancelable && e.target===box && e.currentTarget===box && "
            "!e.defaultPrevented && e.target.checked===(count!==3);"
        "if(count===1){first=e; e.preventDefault(); queueMicrotask(job); throw 7;}"
        "second=e; valid=valid && first!==second; queueMicrotask(job);}"
        "function clickAfter(e){valid=valid && e===current && e.currentTarget===box;"
        "if(count===1 || count===4) valid=valid && e.defaultPrevented; else valid=valid && !e.defaultPrevented;}"
        "function input(e){inputs=inputs+1; valid=valid && e.type==='input' && !e.cancelable && "
            "e.target===box && e.currentTarget===box && e.target.checked===(count!==3) && !e.defaultPrevented;"
        "e.preventDefault(); valid=valid && !e.defaultPrevented;}"
        "function change(e){changes=changes+1; valid=valid && e.type==='change' && !e.cancelable && "
            "e.target===box && e.currentTarget===box && e.target.checked===(count!==3) && !e.defaultPrevented;"
        "e.preventDefault(); valid=valid && !e.defaultPrevented;}"
        "function terminal(e){if(count===4) ({} )+1;}"
        "box.addEventListener('click',click); box.addEventListener('click',clickAfter);"
        "box.addEventListener('click',terminal);"
        "box.addEventListener('input',input); box.addEventListener('change',change);"
        "function firstOk(){return valid && count===1 && jobs===1 && inputs===0 && changes===0 && "
            "first.currentTarget===null && first.defaultPrevented && !box.checked;}"
        "function detached(){let f=first.preventDefault; try {f();} catch(e){return e.name==='TypeError';} return false;}"
        "function oldPrevent(){second.preventDefault(); return first.defaultPrevented && second.defaultPrevented;}"
        "let timerOK=false; function timer(arg){timerOK=arg===undefined;}"
        "function startTimer(){setTimeout(timer,0);} function timerOk(){return timerOK;}"
        "function thirdOk(){return valid && count===3 && jobs===3 && inputs===2 && changes===2 && "
            "!box.checked && !second.defaultPrevented && second.currentTarget===null;}"
        "function fourthOk(){return valid && count===4 && jobs===4 && inputs===2 && changes===2 && "
            "!box.checked && second.defaultPrevented && second.currentTarget===null;}"
        "function secondOk(){return valid && count===2 && jobs===2 && inputs===1 && changes===1 && "
            "first!==second && first.currentTarget===null && second.currentTarget===null && box.checked;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    observer state = {.realm = realm};
    sb_view_set_event_handler(view, forward, &state);
    size_t target = sb_view_focus_next(view, 0);
    assert(target);
    assert(sb_view_activate(view, target) == SB_HANDLED && !sb_view_checked(view, target));
    assert(state.count == 1 && state.types[0] == SB_CLICK &&
           state.statuses[0] == SB_SCRIPT_UNCAUGHT && (state.flags[0] & SB_PREVENT_DEFAULT));
    truth(realm, "firstOk");
    truth(realm, "detached");
    assert(sb_view_activate(view, target) == SB_HANDLED && sb_view_checked(view, target) == 1);
    assert(state.count == 4 && state.types[1] == SB_CLICK && state.types[2] == SB_INPUT &&
           state.types[3] == SB_CHANGE);
    for (unsigned i = 1; i < 4; ++i)
        assert(state.statuses[i] == SB_SCRIPT_OK && !(state.flags[i] & SB_PREVENT_DEFAULT));
    truth(realm, "secondOk");
    truth(realm, "oldPrevent");
    assert(sb_view_activate(view, target) == SB_HANDLED && sb_view_checked(view, target) == 0);
    assert(state.count == 7 && state.statuses[4] == SB_SCRIPT_OK &&
           !(state.flags[4] & SB_PREVENT_DEFAULT));
    truth(realm, "thirdOk");
    assert(sb_script_realm_call(realm, "startTimer", 10, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    int fired = 0;
    assert(sb_script_dom_pump(realm, 0, &fired, &result) == SB_SCRIPT_OK && fired == 1);
    sb_script_result_dispose(&result);
    truth(realm, "timerOk");
    assert(sb_view_activate(view, target) == SB_HANDLED && !sb_view_checked(view, target));
    assert(state.count == 8 && state.types[7] == SB_CLICK && state.statuses[7] == SB_SCRIPT_TYPE &&
           (state.flags[7] & SB_PREVENT_DEFAULT));
    truth(realm, "fourthOk");
    assert(!sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    size_t replacement = sb_view_focus_next(view, 0);
    assert(replacement == target);
    assert(sb_view_activate(view, replacement) == SB_HANDLED && sb_view_checked(view, replacement) == 1);
    assert(state.count == 11);
    for (unsigned i = 8; i < 11; ++i)
        assert(state.statuses[i] == SB_SCRIPT_INVALID && state.flags[i] == 0);
    sb_view_set_event_handler(view, NULL, NULL);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    event_churn();
    event_roots();
    puts("script event object tests passed");
    return 0;
}
