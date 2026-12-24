#include <srvr_browser/script.h>
#include <assert.h>
#include <stdbool.h>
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
    const char source[] = "let a=Array(1000);a[1]='x';let b=Array(1000);b[999]='y';"
        "let huge=Array(4294967294);function left(){return a.splice(0,1);}"
        "function right(){return b.splice(0,0,'z');}function hugeWork(){return huge.splice(0,0,'z');}"
        "function hugeNoop(){return huge.splice(0,0).length===0 && huge.length===4294967294;}"
        "function leftPartial(){return a[0]==='x' && a.length===1000;}"
        "function rightPartial(){return b[1000]==='y' && b.length===1001 && b[0]===undefined;}"
        "function retry(){let x=[1,2];let r=x.splice(0,1,3);return r[0]===1 && x[0]===3;}";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 65536; options.steps = 120;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "left", 4, &result) == SB_SCRIPT_LIMIT);
    assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "leftPartial", 11, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "right", 5, &result) == SB_SCRIPT_LIMIT); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "rightPartial", 12, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "hugeWork", 8, &result) == SB_SCRIPT_LIMIT); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "hugeNoop", 8, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    const char memory_source[] = "let a=['keep',1];function work(){return a.splice(0,1);}"
        "function intact(){return a.length===2 && a[1]===1 && (a[0]==='keep' || a[0]===1);}";
    options = sb_script_defaults();
    assert(sb_script_realm_create(memory_source, strlen(memory_source), &options, &realm, &result) == SB_SCRIPT_OK);
    size_t initial_peak = result.memory_bytes;
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    bool memory_failure = false;
    size_t call_offset = (size_t)(strstr(memory_source, ".splice") - memory_source);
    for (size_t extra=0;extra<1024 && !memory_failure;extra+=8) {
        options.memory_bytes = initial_peak + extra;
        assert(sb_script_realm_create(memory_source, strlen(memory_source), &options, &realm, &result) == SB_SCRIPT_OK);
        sb_script_result_dispose(&result);
        sb_script_status status = sb_script_realm_call(realm, "work", 4, &result);
        bool failed_in_method = status == SB_SCRIPT_LIMIT && result.offset >= call_offset &&
                                strstr(result.message, "memory limit exceeded");
        sb_script_result_dispose(&result);
        if (failed_in_method) {
            status = sb_script_realm_call(realm, "intact", 6, &result);
            memory_failure = status == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN && result.number == 1;
            sb_script_result_dispose(&result);
        }
        assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    }
    assert(memory_failure);
    cancellation state = {0}; options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); state.armed = 1;
    assert(sb_script_realm_call(realm, "right", 5, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result); state.armed = 0;
    assert(sb_script_realm_call(realm, "rightPartial", 12, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}
int main(void) {
    check("let a=[1,2,3];let r=a.splice(1,1,'x','y');Array.isArray(r) && r!==a && "
          "r.join(',')==='2' && a.join(',')==='1,x,y,3';");
    check("let a=[1,2,3];let r=a.splice();let x=[1,2,3];let q=x.splice(undefined);"
          "r.length===0 && a.join(',')==='1,2,3' && q.join(',')==='1,2,3' && x.length===0 && "
          "[1,2,3].splice(1,undefined,'x').length===0;");
    check("let a=Array(5);a[0]='a';a[2]=undefined;a[4]='z';let r=a.splice(0,4);"
          "r.length===4 && r[0]==='a' && r.indexOf(undefined)===2 && a.length===1 && a[0]==='z';");
    check("let a=Array(4);a[1]='x';a[3]=undefined;let r=a.splice(0,1,'a','b');"
          "r.length===1 && r.indexOf(undefined)===-1 && a.length===5 && a[0]==='a' && "
          "a[1]==='b' && a[2]==='x' && a.indexOf(undefined)===4;");
    check("let o={v:7};let a=[o,1,2];let r=a['splice'](-1,1,o);"
          "r[0]===2 && a[0]===o && a[2]===o && (a[0].v=9)===9;");
    check("let a=[];a[0]=a;let r=a.splice(0,1);r[0]===a && a.length===0;");
    check("let a=[1,2];function shrink(){a.length=1;return 0;}let r=a.splice(shrink(),0,7);"
          "r.length===0 && a.length===2 && a[0]===7 && a[1]===1;");
    check("let a=[1,2,3];let r=a.splice(-Infinity,Infinity);r.join(',')==='1,2,3' && a.length===0;");
    check("let a=Array(4294967295);a[0]='safe';try{a.splice(0,0,1);}catch(e){"
          "e.name==='RangeError' && a.length===4294967295 && a[0]==='safe';}");
    check("let f=[1].splice;try{f(0);}catch(e){e.name==='TypeError';}");
    const char *stress = "let o={v:3};let i=0;let ok=true;while(i<300){let a=[{v:i},o,2,3];"
                         "let r=a.splice(0,2,o);if(r[0].v!==i || r[1]!==o || a[0]!==o)ok=false;i++;}ok && o.v===3;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 65536; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result); limits(); puts("array splice passed");
}
