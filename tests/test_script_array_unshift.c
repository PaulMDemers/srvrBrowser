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
    const char source[] = "let a=Array(1000);a[999]='x';let huge=Array(4294967294);"
        "function work(){return a.unshift(9);}function hugeWork(){return huge.unshift(9);}"
        "function partial(){return a[1000]==='x' && a.length===1001 && a[0]===undefined;}"
        "function hugeIntact(){return huge.length===4294967294;}"
        "function retry(){let b=[1,2];return b.unshift(3)===3 && b[0]===3 && b[1]===1;}";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 65536; options.steps = 120;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "partial", 7, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "hugeWork", 8, &result) == SB_SCRIPT_LIMIT); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "hugeIntact", 10, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    const char memory_source[] = "let a=['keep'];function work(){return a.unshift('x');}"
        "function intact(){return (a.length===1 && a[0]==='keep') || "
        "(a.length===2 && a[0]==='keep' && a[1]==='keep');}";
    options = sb_script_defaults();
    assert(sb_script_realm_create(memory_source, strlen(memory_source), &options, &realm, &result) == SB_SCRIPT_OK);
    size_t initial_peak = result.memory_bytes;
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    bool memory_failure = false;
    size_t call_offset = (size_t)(strstr(memory_source, ".unshift") - memory_source);
    for (size_t extra = 0; extra < 512 && !memory_failure; extra += 8) {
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
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result); state.armed = 0;
    assert(sb_script_realm_call(realm, "partial", 7, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}
int main(void) {
    check("let a=[1,2];let n=a.unshift(3,4);n===4 && a.length===4 && a.join(',')==='3,4,1,2';");
    check("let a=Array(3);a[1]=undefined;a[2]='x';let n=a.unshift('new');"
          "n===4 && a.length===4 && a[0]==='new' && a.indexOf(undefined)===2 && a[3]==='x';");
    check("let a=Array(3);a[0]='x';a[2]='y';a.extra=7;let n=a['unshift'](1,2);"
          "n===5 && a[0]===1 && a[1]===2 && a[2]==='x' && a[4]==='y' && "
          "a.indexOf(undefined)===-1 && a.extra===7;");
    check("let a=[];a.unshift()===0 && a.length===0 && [1,2].unshift()===2 && a.unshift===[1].unshift;");
    check("let o={v:7};let a=[1];a.unshift(o);a[0]===o && a[1]===1 && a[0].v===7;");
    check("let a=[1,2];function shrink(){a.length=1;return 3;}"
          "a.unshift(shrink())===2 && a[0]===3 && a[1]===1;");
    check("let a=Array(4294967295);a[0]='safe';let n=a.unshift();"
          "try{a.unshift(1);}catch(e){e.name==='RangeError' && n===4294967295 && "
          "a.length===4294967295 && a[0]==='safe';}");
    check("let f=[1].unshift;try{f(2);}catch(e){e.name==='TypeError';}");
    const char *stress = "let o={v:3};let i=0;let ok=true;while(i<300){let a=[o,{v:i}];"
                         "if(a.unshift({v:i})!==3 || a[1]!==o || a[0].v!==i)ok=false;i++;}ok && o.v===3;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 65536; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result); limits(); puts("array unshift passed");
}
