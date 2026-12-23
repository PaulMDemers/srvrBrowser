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
    sb_script_status first_error;
    unsigned calls;
} observer;
static unsigned forward(void *context, const sb_view *view, const sb_event *event) {
    observer *state = context;
    if (event->phase == SB_AT_TARGET &&
        (event->type == SB_CLICK || event->type == SB_INPUT || event->type == SB_CHANGE)) {
        sb_script_result result;
        sb_event copied = *event;
        assert(sb_script_dom_dispatch(state->realm, view, &copied, &result) == SB_SCRIPT_INVALID);
        sb_script_result_dispose(&result);
        sb_script_status status = sb_script_dom_dispatch(state->realm, view, event, &result);
        if (status != SB_SCRIPT_OK && state->first_error == SB_SCRIPT_OK) state->first_error = status;
        if (status == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_UNDEFINED);
        sb_script_result_dispose(&result);
        ++state->calls;
    }
    return 0;
}
static void call(sb_script_realm *realm, const char *name) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
}
static void truth(sb_script_realm *realm, const char *name) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

int main(void) {
    const char html[] = "<body><input id='a' type='checkbox'><input id='b' type='checkbox'></body>";
    const char script[] =
        "let a=document.getElementById('a'); let b=document.getElementById('b'); let log=0;"
        "function one(){log=log*10+1; return false;} function two(){log=log*10+2;}"
        "function three(){log=log*10+3;} function four(){log=log*10+4;}"
        "function pick(){let other=document.getElementById('b'); other.removeEventListener('change',one); return two;} let alias=one;"
        "function methods(){return a.addEventListener===b.addEventListener && "
        "a.addEventListener!==a.removeEventListener && a.addEventListener!==document.getElementById;}"
        "a.addEventListener('click',alias); a.addEventListener('click',one);"
        "a.addEventListener('click',pick()); alias=two;"
        "a.addEventListener('input',three); a.addEventListener('change',four);"
        "b.addEventListener('click',one);"
        "function firstOk(){return log===1234;} function secondOk(){return log===1;}"
        "function clear(){log=0;}"
        "let round=0; function late(){log=log*10+6;}"
        "function changeList(){log=log*10+5; if(round===0){round=1;"
        "a.removeEventListener('click',late); a.addEventListener('click',late);}}"
        "function dynamic(){a.removeEventListener('click',one); a.removeEventListener('click',two);"
        "a.removeEventListener('input',three); a.removeEventListener('change',four);"
        "a.addEventListener('click',changeList); a.addEventListener('click',late); log=0;}"
        "function dynamicFirst(){return log===5;} function dynamicNext(){return log===56;}"
        "function boom(){throw 7;} function missingError(){missing;} function after(){log=log+1;}"
        "function errors(){a.removeEventListener('click',changeList); a.removeEventListener('click',late);"
        "a.addEventListener('click',boom); a.addEventListener('click',missingError);"
        "a.addEventListener('click',after); log=0;}"
        "function afterOk(){return log===1;}"
        "function detached(){let f=a.addEventListener; try {f('click',one);} catch(e) {return e.name==='TypeError';} return false;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    observer state = {.realm = realm};
    sb_view_set_event_handler(view, forward, &state);
    size_t a = sb_view_focus_next(view, 0), b = sb_view_focus_next(view, 0);
    assert(a && b && a != b);
    assert(sb_view_activate(view, a) == SB_HANDLED && state.first_error == SB_SCRIPT_OK && state.calls == 3);
    truth(realm, "firstOk");
    assert(sb_view_checked(view, a) == 1);
    truth(realm, "methods");
    assert(sb_view_load_html(view, NULL, 1) == -1);
    truth(realm, "firstOk");
    call(realm, "clear");
    assert(sb_view_activate(view, b) == SB_HANDLED && state.first_error == SB_SCRIPT_OK);
    truth(realm, "secondOk");
    truth(realm, "detached");
    call(realm, "dynamic");
    assert(sb_view_activate(view, a) == SB_HANDLED && state.first_error == SB_SCRIPT_OK);
    truth(realm, "dynamicFirst");
    call(realm, "clear");
    assert(!sb_view_layout(view, 240));
    assert(sb_view_activate(view, a) == SB_HANDLED && state.first_error == SB_SCRIPT_OK);
    truth(realm, "dynamicNext");
    call(realm, "errors");
    state.first_error = SB_SCRIPT_OK;
    assert(sb_view_activate(view, a) == SB_HANDLED && state.first_error == SB_SCRIPT_UNCAUGHT);
    truth(realm, "afterOk");
    assert(!sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    size_t replacement = sb_view_focus_next(view, 0);
    assert(replacement == a);
    state.first_error = SB_SCRIPT_OK;
    assert(sb_view_activate(view, replacement) == SB_HANDLED && state.first_error == SB_SCRIPT_INVALID);
    sb_event fake = {.type = SB_CLICK, .phase = SB_AT_TARGET, .target = a};
    assert(sb_script_dom_dispatch(realm, view, &fake, &result) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&result);
    sb_view_set_event_handler(view, NULL, NULL);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    puts("script listener tests passed");
    return 0;
}
