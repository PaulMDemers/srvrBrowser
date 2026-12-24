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
        "function sink(x){n++;return x;}function recurse(x){return [1].filter(recurse);}"
        "function slow(x){while(true){n++;}}"
        "function work(){return huge.filter(sink);}function nested(){return [1].filter(recurse);}"
        "function active(){return [1].filter(slow);}"
        "function retry(){n=0;let b=[1,2].filter(sink);return n===2 && b[0]===1 && b[1]===2;}";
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
                          "function work(){return a.filter(f);}function ping(){return a[0]===1;}";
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
    check("let a=[1,2,3,4];function odd(v,i,x){return x===a && v%2===1;}let b=a.filter(odd);"
          "b!==a && b.length===2 && b[0]===1 && b[1]===3 && a.length===4;");
    check("let a=Array(5);a[1]=undefined;a[3]=3;function yes(v){return true;}let b=a['filter'](yes);"
          "b.length===2 && b.indexOf(undefined)===0 && b[1]===3;");
    check("let a=[1,,3];function f(v,i,x){if(i===0){x[0]=99;x[1]=2;x.length=2;x[3]=4;}return true;}"
          "let b=a.filter(f);b.length===2 && b[0]===1 && b[1]===2 && a[0]===99 && a.length===4;");
    check("let o={v:7};function f(v){v.v=8;return {};}let b=[o].filter(f);b[0]===o && b[0].v===8;");
    check("function no(v){}[1,,2].filter(no).length===0;");
    check("function truth(v){return v;}let b=[0,1,'',2,undefined,'x',null].filter(truth);"
          "b.length===3 && b[0]===1 && b[1]===2 && b[2]==='x';");
    check("function inner(v){return v>1;}function outer(v){return [v].filter(inner).length;}"
          "let b=[1,2,3].filter(outer);b.length===2 && b[0]===2 && b[1]===3;");
    check("let s='';function visit(v){s=s+v;}function f(v){[v].forEach(visit);return v>1;}"
          "let b=[1,2].filter(f);s==='12' && b.length===1 && b[0]===2;");
    check("function twice(v){return v*2;}function f(v){return [v].map(twice)[0]>3;}"
          "let b=[1,2,3].filter(f);b.length===2 && b[0]===2 && b[1]===3;");
    check("let s='';function f(v){s=s+v;if(v===2)throw 'x';return true;}"
          "try{[1,2,3].filter(f);}catch(e){s=s+e;}s==='12x';");
    check("function fail(v){throw 'x';}function outer(v){"
          "try{return [v].filter(fail);}catch(e){return v===2;}}"
          "let b=[1,2].filter(outer);b.length===1 && b[0]===2;");
    check("let b=[[1],2].filter(Array.isArray);b.length===1 && Array.isArray(b[0]);");
    check("try{[].filter();}catch(e){e.name==='TypeError';}");
    check("function f(v){}try{[1].filter(f,{});}catch(e){e.name==='TypeError';}");
    check("function f(v){}let m=[1].filter;try{m(f);}catch(e){e.name==='TypeError';}");
    const char gc[] = "function f(v,i,a){a[i]=null;let j=0;while(j<200){let x=[j,{v:j}];j++;}return true;}"
                      "let b=[{v:1},{v:2},{v:3},{v:4},{v:5}].filter(f);b[0].v===1 && b[4].v===5;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 16384; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits(); memory_cleanup(); puts("array filter passed");
}
