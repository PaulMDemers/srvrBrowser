#include <srvr_browser/script_dom.h>
#include "script/program.h"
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
/* The trusted DOM bridge does not expose tree/name writes. This synthetic
 * indexed host exercises list growth and shrink during callback execution. */
typedef struct { uint32_t count; double values[4]; } simulated_list;
static bool simulated_attach(program *p, void *owner) { p->host.context = owner; return true; }
static void simulated_detach(void *context) { (void)context; }
static bool simulated_valid(const void *context) { return context != NULL; }
static void simulated_running(program *p, bool active) { (void)p; (void)active; }
static bool simulated_node_list(js_value value) { return js_host_id(value) == 17; }
static bool simulated_global(program *p, const instruction *key, bool write, js_value *value, bool *found) {
    (void)write;
    *found = true;
    if (js_matches(p, key->offset, key->name.length, "live"))
        return js_host_object(p, 17, key->offset, value);
    if (js_matches(p, key->offset, key->name.length, "grow") ||
        js_matches(p, key->offset, key->name.length, "shrink")) {
        *value = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = SIZE_MAX, .receiver = 17,
                            .method = js_matches(p, key->offset, key->name.length, "grow") ? 1 : 2};
        return true;
    }
    *found = false;
    return true;
}
static bool simulated_read(program *p, const instruction *key, size_t id, js_value base,
                           void *payload, js_value *out) {
    (void)payload;
    if (id != 17 || !js_matches(p, key->offset, key->name.length, "forEach"))
        return js_raise(&p->s, SB_SCRIPT_TYPE, key->offset, "unsupported host property");
    *out = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = JS_INTRINSIC_FUNCTION,
                      .method = JS_INTRINSIC_NODELIST_FOR_EACH, .instance = JS_INTRINSIC_NODELIST_FOR_EACH};
    if (key->token == JS_LPAREN) { out->object_receiver = true; out->object = base.object; }
    return true;
}
static bool simulated_length(program *p, js_value base, size_t offset, uint32_t *out) {
    (void)base; (void)offset;
    *out = ((simulated_list *)p->host.context)->count;
    return true;
}
static bool simulated_index(program *p, size_t offset, size_t id, js_value base, uint32_t index, js_value *out) {
    (void)offset; (void)id; (void)base;
    const simulated_list *list = p->host.context;
    *out = index < list->count ? (js_value){.kind = SB_SCRIPT_NUMBER, .number = list->values[index]} :
                                 (js_value){.kind = SB_SCRIPT_UNDEFINED};
    return true;
}
static bool simulated_call(program *p, js_value callee, const js_value *args, size_t argc,
                           size_t offset, js_value *out) {
    (void)args; (void)argc; (void)offset;
    simulated_list *list = p->host.context;
    if (callee.method == 1) {
        list->values[0] = 1; list->values[1] = 3; list->values[2] = 4; list->values[3] = 5; list->count = 4;
    } else list->count = 1;
    *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
    return true;
}
static void changing_slots(void) {
    const char source[] = "let saved=live;let trace='';"
        "function g(v,i,l){trace=trace+i+':'+v+':'+(l===saved)+';';if(i===0)grow();}"
        "function s(v,i,l){trace=trace+i+':'+v+':'+(l===saved)+';';if(i===0)shrink();}"
        "function growth(){trace='';saved.forEach(g);return trace==='0:1:true;1:3:true;2:4:true;';}"
        "function shrinking(){trace='';saved['forEach'](s);return trace==='0:1:true;';}";
    simulated_list list = {.count = 3, .values = {1, 2, 3}};
    const js_host host = {.global = simulated_global, .attach = simulated_attach, .detach = simulated_detach,
                          .valid = simulated_valid, .running = simulated_running, .read = simulated_read,
                          .read_index = simulated_index, .indexed_length = simulated_length,
                          .node_list = simulated_node_list, .call = simulated_call};
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(js_realm_create(source, strlen(source), NULL, &host, &list, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "growth", SB_SCRIPT_OK, 1);
    list = (simulated_list){.count = 3, .values = {1, 2, 3}};
    call(realm, "shrinking", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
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
    const char html[] = "<div><span id=a class=item name=shared></span><span id=b class=item name=shared></span>"
                        "<span id=c class=item name=shared></span></div>";
    const char script[] =
        "let nodes=document.querySelectorAll('.item');let live=document.getElementsByName('shared');let trace='';let count=0;"
        "function visit(v,i,list){trace=trace+i+':'+v.id+':'+(list===nodes)+';';v.className='wide';}"
        "function cb(v){count++;}"
        "function liveVisit(v,i,list){trace=trace+i+':'+v.id+':'+(list===live)+';';v.className='wide';}"
        "function liveRun(){trace='';let r=live.forEach(liveVisit);return r===undefined && "
        "trace==='0:a:true;1:b:true;2:c:true;' && live.length===3 && document.querySelectorAll('.wide').length===3;}"
        "function reset(v){v.className='item';}function resetLive(){live['forEach'](reset);return true;}"
        "function liveComputed(){count=0;live['forEach'](cb);return count===3 && live.forEach===live['forEach'];}"
        "function liveInvalid(){try{live.forEach(null);}catch(e){if(e.name!=='TypeError')return false;}"
        "try{live.forEach(cb,{});}catch(e){if(e.name!=='TypeError')return false;}"
        "let f=live.forEach;try{f(cb);}catch(e){return e.name==='TypeError';}return false;}"
        "function liveFailed(){live.forEach(bad);}"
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
        "function liveActive(){live.forEach(slow);}"
        "function recurse(v){nodes.forEach(recurse);}function nested(){nodes.forEach(recurse);}"
        "function liveRecurse(v){live.forEach(liveRecurse);}function liveNested(){live.forEach(liveRecurse);}"
        "let temporary;function temporaryVisit(v,i,l){if(i===0)temporary=null;let j=0;"
        "while(j<300){let q=[j,{v:j}];j++;}count++;}"
        "function transient(){count=0;temporary=document.getElementsByName('shared');"
        "temporary.forEach(temporaryVisit);return count===3 && temporary===null;}"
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
    call(realm, "liveInvalid", SB_SCRIPT_OK, 1);
    call(realm, "empty", SB_SCRIPT_OK, 1);
    call(realm, "builtin", SB_SCRIPT_OK, 1);
    call(realm, "nesting", SB_SCRIPT_OK, 1);
    call(realm, "caught", SB_SCRIPT_OK, 1);
    call(realm, "wrong", SB_SCRIPT_TYPE, 0);
    call(realm, "wrongLive", SB_SCRIPT_TYPE, 0);
    call(realm, "badIndex", SB_SCRIPT_OK, 0);
    call(realm, "failed", SB_SCRIPT_UNCAUGHT, 0);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "liveFailed", SB_SCRIPT_UNCAUGHT, 0);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "liveRun", SB_SCRIPT_OK, 1);
    call(realm, "liveComputed", SB_SCRIPT_OK, 1);
    call(realm, "resetLive", SB_SCRIPT_OK, 1);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    state.armed = 1; call(realm, "active", SB_SCRIPT_CANCELLED, 0); state.armed = 0;
    call(realm, "initial", SB_SCRIPT_OK, 1);
    state.polls = 0; state.armed = 1; call(realm, "liveActive", SB_SCRIPT_CANCELLED, 0); state.armed = 0;
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "nested", SB_SCRIPT_LIMIT, 0);
    call(realm, "liveNested", SB_SCRIPT_LIMIT, 0);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "gc", SB_SCRIPT_OK, 1);
    call(realm, "transient", SB_SCRIPT_OK, 1);
    call(realm, "run", SB_SCRIPT_OK, 1);
    call(realm, "computed", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "computed", SB_SCRIPT_OK, 1);
    assert(!sb_view_load_html(view, "<p>new</p>", 10));
    call(realm, "computed", SB_SCRIPT_INVALID, 0);
    call(realm, "liveComputed", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    options = sb_script_defaults(); options.memory_bytes = 131072; options.steps = 2000;
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "active", SB_SCRIPT_LIMIT, 0);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "liveActive", SB_SCRIPT_LIMIT, 0);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "run", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    memory_cleanup(view);
    sb_view_destroy(view);
    changing_slots();
    puts("NodeList forEach passed");
}
