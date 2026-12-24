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
        "function sink(x){n++;return x;}function recurse(x){return [1].map(recurse);}"
        "function slow(x){while(true){n++;}}"
        "function work(){return huge.map(sink);}function nested(){return [1].map(recurse);}"
        "function active(){return [1].map(slow);}"
        "function retry(){n=0;let b=[1,2].map(sink);return n===2 && b[0]===1 && b[1]===2;}";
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
    const char source[] = "let a=[1,2];function f(v){return {v:v};}"
                          "function work(){return a.map(f);}function ping(){return a[0]===1;}";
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
    check("let a=[1,2,3];function f(v,i,x){if(x===a)return v+i;}let b=a.map(f);"
          "b!==a && b.length===3 && b[0]===1 && b[1]===3 && b[2]===5 && a[1]===2;");
    check("let a=Array(4);a[1]=undefined;a[3]=3;function f(v){return v;}let b=a['map'](f);"
          "b.length===4 && b.indexOf(undefined)===1 && b.indexOf(undefined,2)===-1 && b[3]===3;");
    check("let a=[1,,3];function f(v,i,x){if(i===0){x[1]=2;x.length=2;x[3]=4;}return v*2;}"
          "let b=a.map(f);b.length===3 && b[0]===2 && b[1]===4 && b.indexOf(undefined)===-1 && a.length===4;");
    check("let o={v:7};function f(v){return v;}let b=[o].map(f);b[0]===o && b[0].v===7;");
    check("function f(v){}let b=[1,,2].map(f);b.length===3 && b.indexOf(undefined)===0 && "
          "b.indexOf(undefined,1)===2;");
    check("function inner(v){return v+1;}function outer(v){return [v].map(inner)[0]*2;}"
          "let b=[1,3].map(outer);b[0]===4 && b[1]===8;");
    check("let s='';function inner(v){s=s+v;}function outer(v){[v].forEach(inner);return v;}"
          "let b=[1,2].map(outer);s==='12' && b[1]===2;");
    check("let s='';function f(v){s=s+v;if(v===2)throw 'x';return v;}"
          "try{[1,2,3].map(f);}catch(e){s=s+e;}s==='12x';");
    check("function fail(v){throw 'x';}function outer(v){"
          "try{return [v].map(fail);}catch(e){return e+v;}}"
          "let b=[1,2].map(outer);b[0]==='x1' && b[1]==='x2';");
    check("let b=[[1],2].map(Array.isArray);b[0]===true && b[1]===false;");
    check("try{[].map();}catch(e){e.name==='TypeError';}");
    check("function f(v){}try{[1].map(f,{});}catch(e){e.name==='TypeError';}");
    check("function f(v){}let m=[1].map;try{m(f);}catch(e){e.name==='TypeError';}");
    const char gc[] = "function f(v){let j=0;while(j<200){let x=[j,{v:j}];j++;}return {v:v};}"
                      "let b=[1,2,3,4,5].map(f);b[0].v===1 && b[4].v===5;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 16384; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits(); memory_cleanup(); puts("array map passed");
}
