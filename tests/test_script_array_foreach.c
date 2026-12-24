#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check(const char *source) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_run(source, strlen(source), NULL, &result);
    if (status != SB_SCRIPT_OK || result.kind != SB_SCRIPT_BOOLEAN || result.number != 1)
        fprintf(stderr, "%s: %s (%s)\n", source, sb_script_status_name(status), result.message);
    assert(status == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

typedef struct { int armed; unsigned polls; } cancellation;
static int cancel_poll(void *context) {
    cancellation *state = context;
    return state->armed && ++state->polls >= 100;
}

static void limits(void) {
    const char source[] = "let huge=Array(4294967295);let n=0;"
        "function sink(x){n=n+1;}function recurse(x){[1].forEach(recurse);}"
        "function slow(x){while(true){n=n+1;}}"
        "function work(){return huge.forEach(sink);}function nested(){[1].forEach(recurse);}"
        "function active(){[1].forEach(slow);}"
        "function retry(){n=0;[1,2].forEach(sink);return n===2 && huge.length===4294967295;}";
    sb_script_options options = sb_script_defaults(); options.steps = 300; options.call_depth = 16;
    sb_script_result result = {0}; sb_script_realm *realm = NULL;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (unsigned i = 0; i < 5; ++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
        assert(sb_script_realm_call(realm, "nested", 6, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "call depth exceeded")); sb_script_result_dispose(&result);
        assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
        sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    cancellation state = {0}; options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); state.armed = 1;
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result); state.polls = 0;
    assert(sb_script_realm_call(realm, "active", 6, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result); state.armed = 0;
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

static void memory_cleanup(void) {
    const char source[] = "let a=[1,2];function f(v){}function work(){a.forEach(f);}"
                          "function ping(){return true;}";
    unsigned found = 0;
    for (size_t cap = 4096; cap <= 32768 && !found; cap += 256) {
        sb_script_options options = sb_script_defaults(); options.memory_bytes = cap;
        sb_script_realm *realm = NULL; sb_script_result result = {0};
        sb_script_status status = sb_script_realm_create(source, strlen(source), &options, &realm, &result);
        sb_script_result_dispose(&result);
        if (status != SB_SCRIPT_OK) continue;
        status = sb_script_realm_call(realm, "work", 4, &result);
        sb_script_result_dispose(&result);
        if (status == SB_SCRIPT_LIMIT &&
            sb_script_realm_call(realm, "ping", 4, &result) == SB_SCRIPT_OK && result.number == 1) {
            sb_script_result_dispose(&result);
            for (unsigned i = 0; i < 5; ++i) {
                assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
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
    check("let sum=0;let a=[1,2,3];function add(v,i,arr){if(arr===a)sum=sum+v+i;}"
          "let r=a.forEach(add);r===undefined && sum===9;");
    check("let s='';let a=[1,,3];function mutate(v,i,arr){s=s+i+':'+v+';';"
          "if(i===0){arr[1]=2;arr.length=2;arr[3]=4;}}a['forEach'](mutate);"
          "s==='0:1;1:2;' && a.length===4;");
    check("let s='';function inner(v){s=s+v;}function outer(v){[v,v+1].forEach(inner);}"
          "[1,3].forEach(outer);s==='1234';");
    check("let s='';function stop(v){s=s+v;if(v===2)throw 'stop';}"
          "try{[1,2,3].forEach(stop);}catch(e){s=s+e;}s==='12stop';");
    check("let s='';function fail(v){throw 'x';}function outer(v){"
          "try{[v].forEach(fail);}catch(e){s=s+e+v;}}[1,2].forEach(outer);s==='x1x2';");
    check("let s='';function skip(v){if(v===2)return;s=s+v;}"
          "[1,2,3].forEach(skip);s==='13';");
    check("[1,2].forEach(Array.isArray)===undefined;");
    check("try{[].forEach();}catch(e){e.name==='TypeError';}");
    check("function f(v){}try{[1].forEach(f,{});}catch(e){e.name==='TypeError';}");
    check("function g(v){}let f=[1].forEach;try{f(g);}catch(e){e.name==='TypeError';}");
    const char gc[] = "let a=[{v:7}];function f(v,i,arr){let j=0;while(j<300){let x=[j,{v:j}];j++;}"
                      "if(v.v===7 && arr===a)a[0].v=8;}a.forEach(f);a[0].v===8;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 16384; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits(); memory_cleanup(); puts("array forEach passed");
}
