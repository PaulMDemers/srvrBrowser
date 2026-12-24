#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}

static void call(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != SB_SCRIPT_OK || result.kind != SB_SCRIPT_BOOLEAN || result.number != 1)
        fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(status), result.message);
    assert(status == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}


typedef struct { int armed; unsigned polls; } cancellation;

static int cancel_poll(void *context) {
    cancellation *state = context;
    return state->armed && ++state->polls >= 50;
}

static void limits(void) {
    const char html[] = "<div id=a 3=three true=yes></div>";
    const char script[] = "let a=document.getElementById('a');"
                          "function work(){while(true){a.getAttribute(3);a.hasAttribute(true);}}"
                          "function intact(){return a.getAttribute(3)==='three' && a.hasAttribute(true);}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 150;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int i = 0; i < 20; ++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(result.message && strstr(result.message, "step limit exceeded"));
        sb_script_result_dispose(&result);
    }
    call(realm, "intact");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    cancellation state = {0};
    options = sb_script_defaults();
    options.cancelled = cancel_poll;
    options.context = &state;
    realm = NULL;
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    state.armed = 1;
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result);
    state.armed = 0;
    call(realm, "intact");
    assert(!sb_view_load_html(view, "<p>new</p>", 10));
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void xml(void) {
    const char html[] = "<html xmlns='http://www.w3.org/1999/xhtml'><head><title>x</title></head>"
                        "<body><div id='a' true='yes' FALSE='upper' null='nil'/></body></html>";
    const char script[] = "let a=document.getElementById('a');"
                          "function read(){return a.getAttribute(true)==='yes' && !a.hasAttribute(false) && "
                          "a.getAttribute('FALSE')==='upper' && a.getAttribute(null)==='nil';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_xhtml(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "read");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

int main(void) {
    const char html[] = "<div id=a 3=three true=yes false=no null=empty undefined=missing nan=nan></div>";
    const char script[] = "let a=document.getElementById('a');"
                          "function read(){return a.getAttribute(3)==='three' && a.hasAttribute(true) && "
                          "a.getAttribute(null)==='empty' && a.getAttribute(undefined)==='missing' && "
                          "a.getAttribute(false)==='no' && a.getAttribute(NaN)==='nan' && "
                          "a.getAttribute(4)===null && !a.hasAttribute(4);}"
                          "function stage(){a.className='wide';return a.getAttribute('class')==='wide' && "
                          "a.hasAttribute(true) && a.getAttribute(3)==='three';}"
                          "function persisted(){return a.getAttribute('class')==='wide' && a.getAttribute(3)==='three';}"
                          "function noarg(){try{a.getAttribute();}catch(e){return e.name==='TypeError';}return false;}"
                          "function detached(){let f=a.hasAttribute;try{f(true);}catch(e){return e.name==='TypeError';}return false;}"
                          "function churn(){let i=0;while(i<400){if(a.getAttribute(3)!=='three' || !a.hasAttribute(true))return false;i++;}return true;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "read");
    call(realm, "noarg");
    call(realm, "detached");
    call(realm, "churn");
    call(realm, "stage");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "persisted");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    limits();
    xml();
    puts("attribute name coercion passed");
    return 0;
}
