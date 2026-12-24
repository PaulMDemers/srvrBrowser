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
                          "function work(){while(true){a.classList.add(3);a.classList.remove(3);}}"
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
    const char html[] = "<div id=a class='  a a  '></div><div id=b></div>"
                        "<div id=c></div><a id=link class=old href=safe>link</a><h1 id=blocked>h</h1>";
    const char script[] = "let a=document.getElementById('a');let b=document.getElementById('b');"
                          "let c=document.getElementById('c');let link=document.getElementById('link');"
                          "let heading=document.getElementById('blocked');"
                          "function work(){a.classList.add(1,true,null,undefined,1);b.classList.add();"
                          "return a.className==='a 1 true null undefined' && a.classList.contains(1) && "
                          "!b.hasAttribute('class') && b.className==='';}"
                          "function more(){a.classList.remove(false,1);if(a.className!=='a true null undefined')return false;"
                          "if(!a.classList.toggle(3) || !a.classList.contains(3))return false;"
                          "if(!a.classList.replace(3,false) || !a.classList.contains(false))return false;"
                          "a.classList.add(0,-0,Infinity);link.classList.add(true);"
                          "return a.className==='a true null undefined false 0 Infinity' && "
                          "link.classList.contains(true) && link.getAttribute('href')==='safe';}"
                          "function noop(){c.classList.remove();c.classList.remove('x');"
                          "return !c.hasAttribute('class') && !c.classList.toggle(2,false); }"
                          "function validation(){try{a.classList.add(5,'bad token');return false;}catch(e){"
                          "if(e.name!=='InvalidCharacterError' || a.classList.contains(5))return false;}"
                          "try{a.classList.replace('bad token','');}catch(e){return e.name==='SyntaxError';}return false;}"
                          "function noarg(){try{a.classList.contains();}catch(e){return e.name==='TypeError';}return false;}"
                          "function failed(){a.classList.add(42);missing;}"
                          "function stable(){return !a.classList.contains(42) && a.classList.contains(false) && "
                          "link.getAttribute('href')==='safe';}"
                          "function unsupported(){a.classList.add({});}"
                          "function blocked(){heading.classList.add(true);}"
                          "function churn(){let i=0;while(i<400){a.classList.add(i);a.classList.remove(i);i++;}return true;}";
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
    call(realm, "more");
    call(realm, "noop");
    call(realm, "validation");
    call(realm, "noarg");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "stable");
    assert(sb_script_realm_call(realm, "failed", 6, &result) == SB_SCRIPT_REFERENCE);
    sb_script_result_dispose(&result);
    call(realm, "stable");
    const char *rejected[] = {"blocked", "unsupported"};
    for (size_t i = 0; i < sizeof rejected / sizeof rejected[0]; ++i) {
        assert(sb_script_realm_call(realm, rejected[i], strlen(rejected[i]), &result) == SB_SCRIPT_TYPE);
        sb_script_result_dispose(&result);
    }
    call(realm, "churn");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    limits();
    puts("class token coercion passed");
    return 0;
}
