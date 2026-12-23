#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <limits.h>
#include <stdint.h>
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
static void pump(sb_script_realm *realm, uint64_t time, sb_script_status expected, int did_fire) {
    int fired = -1;
    sb_script_result result;
    assert(sb_script_dom_pump(realm, time, &fired, &result) == expected && fired == did_fire);
    if (expected == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
}
typedef struct { sb_script_realm *realm; int seen; } observer;
static unsigned during_event(void *context, const sb_view *view, const sb_event *event) {
    (void)view;
    observer *state = context;
    if (event->phase == SB_AT_TARGET && event->type == SB_CLICK) {
        pump(state->realm, 0, SB_SCRIPT_INVALID, 0);
        int wait = 99;
        assert(sb_script_dom_clock(state->realm, 0, &wait) == SB_SCRIPT_INVALID && wait == -1);
        state->seen = 1;
    }
    return 0;
}

typedef struct { sb_script_realm *realm; sb_script_result *active; int armed, seen; } poll_state;
static int nested_pump(void *context) {
    poll_state *state = context;
    if (state->armed && !state->seen) {
        state->seen = 1;
        sb_script_result before = *state->active;
        int fired = -1;
        assert(sb_script_dom_pump(state->realm, 0, &fired, state->active) == SB_SCRIPT_INVALID && fired == 0);
        assert(state->active->kind == before.kind && state->active->steps == before.steps &&
               state->active->offset == before.offset && state->active->string == before.string);
    }
    return 0;
}

int main(void) {
    const char html[] = "<body><input type='checkbox'></body>";
    const char script[] =
        "let log=0; function one(){log=log*10+1;} function two(){log=log*10+2;}"
        "let alias=one; setTimeout(alias,-10); alias=two; setTimeout(two,0);"
        "let cancelled=setTimeout(two,5); clearTimeout(cancelled); clearTimeout(777); clearTimeout();"
        "function okOne(){return log===1;} function okTwo(){return log===12;}"
        "let nesting=0; function again(){nesting=nesting+1; if(nesting<7) setTimeout(again,0);}"
        "function start(){setTimeout(again,0);} function six(){return nesting===6;}"
        "function seven(){return nesting===7;}"
        "function badString(){setTimeout('one',0);} function badFraction(){setTimeout(one,1/2);}"
        "function badExtra(){setTimeout(one,0,1);} function badClear(){clearTimeout(1,2);}"
        "function shadow(){let setTimeout=7; return setTimeout===7;}"
        "function ordered(){log=0; let schedule=setTimeout; let late=schedule(one,9);"
        "let middle=schedule(one,6); let early=schedule(two,3); let now=schedule(one);"
        "clearTimeout(middle); return late>0 && middle>0 && early>0 && now>0 && "
        "late!==middle && late!==early && late!==now && middle!==early && middle!==now && early!==now;}"
        "function orderNow(){return log===1;} function orderEarly(){return log===12;}"
        "function orderLate(){return log===121;}"
        "function later(){setTimeout(one,1);}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    sb_script_result result;
    sb_script_realm *realm = NULL;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    observer state = {.realm = realm};
    sb_view_set_event_handler(view, during_event, &state);
    size_t target = sb_view_focus_next(view, 0);
    assert(target && sb_view_activate(view, target) == SB_HANDLED && state.seen);
    sb_view_set_event_handler(view, NULL, NULL);
    pump(realm, 0, SB_SCRIPT_OK, 1); truth(realm, "okOne");
    pump(realm, 0, SB_SCRIPT_OK, 1); truth(realm, "okTwo");
    pump(realm, 0, SB_SCRIPT_OK, 0);
    pump(realm, 5, SB_SCRIPT_OK, 0);
    pump(realm, 4, SB_SCRIPT_INVALID, 0);
    call(realm, "badString", SB_SCRIPT_TYPE);
    call(realm, "badFraction", SB_SCRIPT_TYPE);
    call(realm, "badExtra", SB_SCRIPT_TYPE);
    call(realm, "badClear", SB_SCRIPT_TYPE);
    truth(realm, "shadow");
    call(realm, "start", SB_SCRIPT_OK);
    for (int i = 0; i < 6; ++i) pump(realm, 5, SB_SCRIPT_OK, 1);
    truth(realm, "six");
    pump(realm, 5, SB_SCRIPT_OK, 0);
    pump(realm, 8, SB_SCRIPT_OK, 0);
    pump(realm, 9, SB_SCRIPT_OK, 1); truth(realm, "seven");
    truth(realm, "ordered");
    pump(realm, 9, SB_SCRIPT_OK, 1); truth(realm, "orderNow");
    pump(realm, 11, SB_SCRIPT_OK, 0);
    pump(realm, 12, SB_SCRIPT_OK, 1); truth(realm, "orderEarly");
    pump(realm, 15, SB_SCRIPT_OK, 0);
    pump(realm, 18, SB_SCRIPT_OK, 1); truth(realm, "orderLate");
    pump(realm, UINT64_MAX, SB_SCRIPT_OK, 0);
    call(realm, "later", SB_SCRIPT_LIMIT);
    sb_script_realm *plain = NULL;
    assert(sb_script_realm_create("1;", 2, NULL, &plain, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    pump(plain, 0, SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(plain) == SB_SCRIPT_OK);
    assert(sb_script_run("setTimeout;", 11, NULL, &result) == SB_SCRIPT_REFERENCE);
    sb_script_result_dispose(&result);
    const char replacement[] = "<p>new</p>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement)));
    pump(realm, UINT64_MAX, SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);

    const char clock_script[] =
        "let runs=0; let timer=0; function tick(){runs=runs+1;} function job(){}"
        "function arm(){timer=setTimeout(tick,5);} function huge(){timer=setTimeout(tick,2147483647);}"
        "function cancel(){clearTimeout(timer);} function once(){return runs===1;} queueMicrotask(job);";
    view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    realm = NULL;
    assert(sb_script_dom_create(view, clock_script, strlen(clock_script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    int wait = 99;
    assert(sb_script_dom_clock(realm, 100, &wait) == SB_SCRIPT_INVALID && wait == -1);
    assert(sb_script_dom_checkpoint(realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_clock(realm, 100, NULL) == SB_SCRIPT_INVALID);
    assert(sb_script_dom_clock(realm, 100, &wait) == SB_SCRIPT_OK && wait == -1);
    call(realm, "arm", SB_SCRIPT_OK);
    assert(sb_script_dom_clock(realm, 104, &wait) == SB_SCRIPT_OK && wait == 1);
    assert(sb_script_dom_clock(realm, 103, &wait) == SB_SCRIPT_INVALID && wait == -1);
    assert(sb_script_dom_clock(realm, 105, &wait) == SB_SCRIPT_OK && wait == 0);
    assert(sb_script_dom_clock(realm, 105, &wait) == SB_SCRIPT_OK && wait == 0);
    pump(realm, 104, SB_SCRIPT_INVALID, 0);
    pump(realm, 105, SB_SCRIPT_OK, 1);
    assert(sb_script_dom_clock(realm, 105, &wait) == SB_SCRIPT_OK && wait == -1);
    pump(realm, 105, SB_SCRIPT_OK, 0);
    truth(realm, "once");
    call(realm, "huge", SB_SCRIPT_OK);
    assert(sb_script_dom_clock(realm, 105, &wait) == SB_SCRIPT_OK && wait == INT_MAX);
    call(realm, "cancel", SB_SCRIPT_OK);
    assert(sb_script_dom_clock(realm, 105, &wait) == SB_SCRIPT_OK && wait == -1);
    call(realm, "arm", SB_SCRIPT_OK);
    assert(!sb_view_load_html(view, replacement, strlen(replacement)));
    assert(sb_script_dom_clock(realm, 110, &wait) == SB_SCRIPT_INVALID && wait == -1);
    pump(realm, 110, SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);

    const char failure_script[] =
        "let value=0; function fail(){throw 3;} function spin(){while(true){}}"
        "function good(){value=42;} function ok(){return value===42;}"
        "setTimeout(fail,0); setTimeout(spin,0); setTimeout(good,0);";
    view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    poll_state nested = {0};
    sb_script_options options = sb_script_defaults(); options.steps = 200;
    options.cancelled = nested_pump; options.context = &nested;
    realm = NULL;
    assert(sb_script_dom_create(view, failure_script, strlen(failure_script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    nested.realm = realm; nested.active = &result; nested.armed = 1;
    int fired = -1;
    assert(sb_script_dom_pump(realm, 0, &fired, &result) == SB_SCRIPT_UNCAUGHT && fired == 1 && nested.seen);
    sb_script_result_dispose(&result);
    nested.armed = 0;
    pump(realm, 0, SB_SCRIPT_LIMIT, 1);
    pump(realm, 0, SB_SCRIPT_OK, 1); truth(realm, "ok");
    pump(realm, 0, SB_SCRIPT_OK, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    puts("script timer tests passed");
    return 0;
}
