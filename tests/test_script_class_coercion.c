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
    const char html[] = "<div id=a class=old></div>";
    const char script[] = "let a=document.getElementById('a');"
                          "function work(){while(true){a.className=true;}}"
                          "function intact(){return a.className==='old';}";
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
        call(realm, "intact");
    }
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

int main(void) {
    const char html[] = "<div id=a class=old></div><div id=b></div><a id=link href=safe class=old>link</a><h1 id=blocked>h</h1>";
    const char script[] = "let a=document.getElementById('a');let b=document.getElementById('b');"
                          "let link=document.getElementById('link');let heading=document.getElementById('blocked');"
                          "function work(){a.className=1;if(a.className!=='1')return false;"
                          "a.className=null;if(a.className!=='null')return false;"
                          "a.classList.value=true;if(a.getAttribute('class')!=='true')return false;"
                          "a.classList=false;if(a.className!=='false')return false;"
                          "a.className=undefined;if(a.className!=='undefined')return false;"
                          "a.className=NaN;if(a.className!=='NaN')return false;"
                          "b.classList.value=null;link.className=true;"
                          "return b.hasAttribute('class') && b.className==='null' && "
                          "link.classList.contains('true') && link.getAttribute('href')==='safe';}"
                          "function staged(){return a.className==='NaN' && b.className==='null' && "
                          "link.className==='true' && link.getAttribute('href')==='safe';}"
                          "function fail(){a.className=3;missing;}"
                          "function blocked(){heading.className=true;}"
                          "function badText(){a.textContent={};}"
                          "function unsupported(){a.className={};}"
                          "function churn(){let i=0;while(i<400){a.className=i;i++;}return a.className==='399';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 262144;
    options.steps = 1000000;
    sb_script_status create_status = sb_script_dom_create(view, script, strlen(script), &options, &realm, &result);
    if (create_status != SB_SCRIPT_OK) fprintf(stderr, "create: %s (%s)\n", sb_script_status_name(create_status), result.message);
    assert(create_status == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "work");
    call(realm, "staged");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "staged");
    assert(sb_script_realm_call(realm, "fail", 4, &result) == SB_SCRIPT_REFERENCE);
    sb_script_result_dispose(&result);
    call(realm, "staged");
    const char *rejected[] = {"blocked", "badText", "unsupported"};
    for (size_t i = 0; i < sizeof rejected / sizeof rejected[0]; ++i) {
        assert(sb_script_realm_call(realm, rejected[i], strlen(rejected[i]), &result) == SB_SCRIPT_TYPE);
        sb_script_result_dispose(&result);
        call(realm, "staged");
    }
    call(realm, "churn");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    limits();
    puts("class property coercion passed");
    return 0;
}
