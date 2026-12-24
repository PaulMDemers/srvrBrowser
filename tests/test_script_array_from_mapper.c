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
        "function f(v,i){return v;}function recurse(v){return Array.from([1],recurse);}"
        "function slow(v){while(true){n++;}}"
        "function work(){return Array.from(huge,f);}function nested(){return Array.from([1],recurse);}"
        "function active(){return Array.from([1],slow);}"
        "function retry(){let a=Array.from([1,2],f);return a.length===2 && a[1]===2;}";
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
                          "function work(){return Array.from(a,f);}function ping(){return a[0]===1;}";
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
    check("function f(v,i){return i+':'+v;}let a=Array.from('A🌙B',f);"
          "a.length===3 && a[0]==='0:A' && a[1]==='1:🌙' && a[2]==='2:B';");
    check("function f(v,i){return i+':'+v;}let a=Array.from('\\ud800x\\udc00',f);"
          "a.length===3 && a[0]==='0:\\ud800' && a[1]==='1:x' && a[2]==='2:\\udc00';");
    check("let n=0;function f(v,i){n++;return v;}let a=Array.from([,undefined,7],f);"
          "n===3 && a.length===3 && a.indexOf(undefined)===0 && a.indexOf(undefined,1)===1 && a[2]===7;");
    check("let a=[1,2];function f(v,i){if(i===0)a.push(3);return v+i;}"
          "let b=Array.from(a,f);b.length===3 && b[0]===1 && b[1]===3 && b[2]===5;");
    check("let a=[1,2,3];function f(v,i){if(i===0)a.length=1;return v;}"
          "let b=Array.from(a,f);b.length===1 && b[0]===1;");
    check("function f(v,i){return i;}let a=Array.from('🌙x',f,undefined);a[0]===0 && a[1]===1;");
    check("function f(v,i,extra){return extra===undefined;}Array.from([1],f)[0]===true;");
    check("function f(v){return v;}Array.from([1],f,undefined,'ignored')[0]===1;");
    check("function g(v){return v+'!';}function f(v){return Array.from('x',g)[0]+v;}"
          "let a=Array.from([1,2],f);a[0]==='x!1' && a[1]==='x!2';");
    check("let s='';function f(v){s=s+v;if(v===2)throw 'x';return v;}"
          "try{Array.from([1,2,3],f);}catch(e){s=s+e;}s==='12x';");
    check("let a=Array.from([[1],2],Array.isArray);a[0]===true && a[1]===false;");
    check("try{Array.from([1],null);}catch(e){e.name==='TypeError';}");
    check("function f(v){return v;}try{Array.from([1],f,{});}catch(e){e.name==='TypeError';}");
    check("function f(v){return v;}try{Array.from({},f);}catch(e){e.name==='TypeError';}");
    const char gc[] = "function f(v,i){let j=0;while(j<200){let x=[j,{v:j}];j++;}return {v:v};}"
                      "let b=Array.from([1,2,3,4],f);b[0].v===1 && b[3].v===4;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 16384; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    const char string_gc[] = "function f(v){let j=0;while(j<200){let x=[j,{v:j}];j++;}return v;}"
                             "let b=Array.from('A'+'🌙',f);b.length===2 && b[0]==='A' && b[1]==='🌙';";
    assert(sb_script_run(string_gc, strlen(string_gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits(); memory_cleanup(); puts("Array.from mapper passed");
}
