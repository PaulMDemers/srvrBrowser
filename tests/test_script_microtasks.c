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
static void checkpoint(sb_script_realm *realm, sb_script_status expected) {
    sb_script_result result;
    assert(sb_script_dom_checkpoint(realm, &result) == expected);
    if (expected == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
}
static void pump(sb_script_realm *realm, uint64_t now, sb_script_status expected, int expected_fired) {
    sb_script_result result;
    int fired = -1;
    assert(sb_script_dom_pump(realm, now, &fired, &result) == expected && fired == expected_fired);
    if (expected == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
}

int main(void) {
    const char html[] = "<p id='note'>Original</p>";
    const char script[] =
        "let log=0; function a(){log=log*10+1; queueMicrotask(c);}"
        "function b(){log=log*10+2;} function c(){log=log*10+3;}"
        "function e(){log=log*10+5;} function timer(){log=log*10+4; queueMicrotask(e);}"
        "let alias=a; queueMicrotask(alias); alias=b; queueMicrotask(b); setTimeout(timer,0);"
        "function microOk(){return log===123;} function timerOk(){return log===12345;}"
        "function badString(){queueMicrotask('a');} function badHost(){queueMicrotask(setTimeout);}"
        "function badExtra(){queueMicrotask(a,1);}"
        "function explode(){throw 7;} function reference(){missing;} function tail(){log=log+1;}"
        "function errors(){log=0; queueMicrotask(explode); queueMicrotask(reference); queueMicrotask(tail);}"
        "function tailOk(){return log===1;}"
        "function microThrow(){missing;} function badTimer(){queueMicrotask(microThrow); throw 2;}"
        "function scheduleBad(){setTimeout(badTimer,0);}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    pump(realm, 0, SB_SCRIPT_INVALID, 0);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_INVALID);
    checkpoint(realm, SB_SCRIPT_OK);
    truth(realm, "microOk");
    pump(realm, 0, SB_SCRIPT_OK, 1);
    truth(realm, "timerOk");
    pump(realm, 0, SB_SCRIPT_OK, 0);
    call(realm, "badString", SB_SCRIPT_TYPE);
    call(realm, "badHost", SB_SCRIPT_TYPE);
    call(realm, "badExtra", SB_SCRIPT_TYPE);
    call(realm, "errors", SB_SCRIPT_OK);
    checkpoint(realm, SB_SCRIPT_UNCAUGHT);
    truth(realm, "tailOk");
    checkpoint(realm, SB_SCRIPT_OK);
    call(realm, "scheduleBad", SB_SCRIPT_OK);
    pump(realm, 0, SB_SCRIPT_UNCAUGHT, 1);
    checkpoint(realm, SB_SCRIPT_OK);
    const char replacement[] = "<p>Replacement</p>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement)));
    checkpoint(realm, SB_SCRIPT_INVALID);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    assert(sb_script_run("queueMicrotask;", 15, NULL, &result) == SB_SCRIPT_REFERENCE);
    sb_script_result_dispose(&result);

    const char runaway[] =
        "let n=0; function again(){n=n+1; queueMicrotask(again);}"
        "function start(){queueMicrotask(again);} function good(){n=42;}"
        "function reset(){queueMicrotask(good);} function ok(){return n===42;}";
    view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    sb_script_options options = sb_script_defaults(); options.steps = 400;
    realm = NULL;
    assert(sb_script_dom_create(view, runaway, strlen(runaway), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "start", SB_SCRIPT_OK);
    checkpoint(realm, SB_SCRIPT_LIMIT);
    checkpoint(realm, SB_SCRIPT_OK);
    call(realm, "reset", SB_SCRIPT_OK);
    checkpoint(realm, SB_SCRIPT_OK);
    truth(realm, "ok");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    puts("script microtask tests passed");
    return 0;
}
