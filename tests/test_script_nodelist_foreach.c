#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static void call(sb_script_realm *realm, const char *name, sb_script_status expected, int truth) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != expected || (truth && (result.kind != SB_SCRIPT_BOOLEAN || result.number != 1)))
        fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(status), result.message);
    assert(status == expected);
    if (truth) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
typedef struct { int armed; unsigned polls; } cancellation;
static int cancel_poll(void *context) {
    cancellation *state = context;
    return state->armed && ++state->polls >= 100;
}
static void memory_cleanup(sb_view *view) {
    const char source[] = "let nodes=document.querySelectorAll('.item');function f(v){let a=[];let i=0;"
                          "while(i<100){a[i]=i;i++;}}"
                          "function work(){nodes.forEach(f);}function ping(){return nodes.length===3;}";
    unsigned found = 0;
    for (size_t cap = 4096; cap <= 65536 && !found; cap += 256) {
        sb_script_options options = sb_script_defaults(); options.memory_bytes = cap;
        sb_script_realm *realm = NULL; sb_script_result result = {0};
        sb_script_status status = sb_script_dom_create(view, source, strlen(source), &options, &realm, &result);
        sb_script_result_dispose(&result);
        if (status != SB_SCRIPT_OK) continue;
        status = sb_script_realm_call(realm, "work", 4, &result);
        bool memory_limited = status == SB_SCRIPT_LIMIT && strstr(result.message, "memory limit exceeded");
        sb_script_result_dispose(&result);
        if (memory_limited &&
            sb_script_realm_call(realm, "ping", 4, &result) == SB_SCRIPT_OK && result.number == 1) {
            sb_script_result_dispose(&result);
            for (unsigned i = 0; i < 5; ++i) {
                assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
                assert(strstr(result.message, "memory limit exceeded"));
                sb_script_result_dispose(&result);
                assert(sb_script_realm_call(realm, "ping", 4, &result) == SB_SCRIPT_OK && result.number == 1);
                sb_script_result_dispose(&result);
            }
            found = 1;
        } else sb_script_result_dispose(&result);
        assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    }
    assert(found);
}
int main(void) {
    const char html[] = "<div><span id=a class=item></span><span id=b class=item></span><span id=c class=item></span></div>";
    const char script[] =
        "let nodes=document.querySelectorAll('.item');let trace='';let count=0;"
        "function visit(v,i,list){trace=trace+i+':'+v.id+':'+(list===nodes)+';';v.className='wide';}"
        "function cb(v){count++;}"
        "function initial(){return nodes.length===3 && document.querySelectorAll('.item').length===3 && "
        "document.querySelectorAll('.wide').length===0;}"
        "function run(){trace='';let x=nodes.forEach(visit);return x===undefined && "
        "trace==='0:a:true;1:b:true;2:c:true;' && nodes.length===3 && "
        "document.querySelectorAll('.wide').length===3 && document.querySelectorAll('.item').length===0;}"
        "function computed(){count=0;nodes['forEach'](cb);return count===3 && nodes.forEach===nodes['forEach'];}"
        "function builtin(){nodes.forEach(Array.isArray);return true;}"
        "function inner(v){count++;}function outer(v,i){if(i===0)nodes.forEach(inner);}"
        "function nesting(){count=0;nodes.forEach(outer);return count===3;}"
        "function throwOnly(v){throw 'caught';}function caught(){let s='';"
        "try{nodes.forEach(throwOnly);}catch(e){s=e;}return s==='caught';}"
        "function invalid(){try{nodes.forEach(null);}catch(e){if(e.name!=='TypeError')return false;}"
        "try{nodes.forEach(cb,{});}catch(e){if(e.name!=='TypeError')return false;}"
        "let f=nodes.forEach;try{f(cb);}catch(e){return e.name==='TypeError';}return false;}"
        "function bad(v){v.className='bad';throw 'x';}function failed(){nodes.forEach(bad);}"
        "function empty(){count=0;document.querySelectorAll('.absent').forEach(cb);return count===0;}"
        "function churn(v){let i=0;while(i<100){let x=[i,{v:i}];i++;}count++;}"
        "function gc(){count=0;nodes.forEach(churn);return count===3;}"
        "function slow(v){v.className='bad';while(true){count++;}}function active(){nodes.forEach(slow);}"
        "function recurse(v){nodes.forEach(recurse);}function nested(){nodes.forEach(recurse);}"
        "function wrong(){document.getElementById('a').children.forEach(cb);}"
        "function wrongLive(){document.getElementsByClassName('item')['forEach'](cb);}"
        "function badIndex(){document.getElementById('a').dataset['forEach'];}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 131072; options.steps = 1000000;
    options.call_depth = 16;
    cancellation state = {0}; options.cancelled = cancel_poll; options.context = &state;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "invalid", SB_SCRIPT_OK, 1);
    call(realm, "empty", SB_SCRIPT_OK, 1);
    call(realm, "builtin", SB_SCRIPT_OK, 1);
    call(realm, "nesting", SB_SCRIPT_OK, 1);
    call(realm, "caught", SB_SCRIPT_OK, 1);
    call(realm, "wrong", SB_SCRIPT_TYPE, 0);
    call(realm, "wrongLive", SB_SCRIPT_TYPE, 0);
    call(realm, "badIndex", SB_SCRIPT_OK, 0);
    call(realm, "failed", SB_SCRIPT_UNCAUGHT, 0);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    state.armed = 1; call(realm, "active", SB_SCRIPT_CANCELLED, 0); state.armed = 0;
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "nested", SB_SCRIPT_LIMIT, 0);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "gc", SB_SCRIPT_OK, 1);
    call(realm, "run", SB_SCRIPT_OK, 1);
    call(realm, "computed", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "computed", SB_SCRIPT_OK, 1);
    assert(!sb_view_load_html(view, "<p>new</p>", 10));
    call(realm, "computed", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    options = sb_script_defaults(); options.memory_bytes = 131072; options.steps = 2000;
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "active", SB_SCRIPT_LIMIT, 0);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "run", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    memory_cleanup(view);
    sb_view_destroy(view);
    puts("static NodeList forEach passed");
}
