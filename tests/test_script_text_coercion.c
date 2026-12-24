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
    const char html[] = "<div id=a>old</div><p id=b>before</p><span id=c>before</span>"
                        "<a id=link href=safe>link</a><h1 id=heading>heading</h1><div id=nested><b>nested</b></div>";
    const char script[] = "let a=document.getElementById('a');"
                          "function work(){while(true){a.textContent=true;}}"
                          "function intact(){return a.textContent==='old';}";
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
    const char html[] = "<div id=a>old</div><p id=b>before</p><span id=c>before</span>"
                        "<a id=link href=safe>link</a><h1 id=heading>heading</h1><div id=nested><b>nested</b></div>";
    const char script[] = "let a=document.getElementById('a');let b=document.getElementById('b');"
                          "let c=document.getElementById('c');let link=document.getElementById('link');"
                          "let heading=document.getElementById('heading');let nested=document.getElementById('nested');"
                          "function work(){a.textContent=1;if(a.textContent!=='1')return false;"
                          "a.textContent=null;if(a.textContent!=='')return false;"
                          "a.textContent=undefined;if(a.textContent!=='')return false;"
                          "a.textContent=true;if(a.textContent!=='true')return false;"
                          "a.textContent=false;if(a.textContent!=='false')return false;"
                          "a.textContent=NaN;if(a.textContent!=='NaN')return false;"
                          "a.textContent=Infinity;b.textContent=0;c.textContent=null;"
                          "return a.textContent==='Infinity' && b.textContent==='0' && c.textContent==='';}"
                          "function staged(){return a.textContent==='Infinity' && b.textContent==='0' && "
                          "c.textContent==='' && link.getAttribute('href')==='safe';}"
                          "function fail(){a.textContent=777;missing;}"
                          "function badObject(){a.textContent={};}"
                          "function blocked(){heading.textContent=true;}"
                          "function nestedBlocked(){nested.textContent=1;}"
                          "function linkBlocked(){link.textContent=1;}"
                          "function churn(){let i=0;while(i<400){a.textContent=i;i++;}return a.textContent==='399';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 262144;
    options.steps = 1000000;
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "work");
    call(realm, "staged");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "staged");
    assert(sb_script_realm_call(realm, "fail", 4, &result) == SB_SCRIPT_REFERENCE);
    sb_script_result_dispose(&result);
    call(realm, "staged");
    const char *rejected[] = {"badObject", "blocked", "nestedBlocked", "linkBlocked"};
    for (size_t i = 0; i < sizeof rejected / sizeof rejected[0]; ++i) {
        assert(sb_script_realm_call(realm, rejected[i], strlen(rejected[i]), &result) == SB_SCRIPT_TYPE);
        sb_script_result_dispose(&result);
        call(realm, "staged");
    }
    call(realm, "churn");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    limits();
    puts("textContent primitive coercion passed");
    return 0;
}
