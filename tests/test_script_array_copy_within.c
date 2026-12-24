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
    const char source[] = "let a=Array(1000);a[1]='x';let huge=Array(4294967295);"
        "function work(){return a.copyWithin(0,1);}function hugeWork(){return huge.copyWithin(0,1);}"
        "function partial(){return a[0]==='x' && a.length===1000;}"
        "function retry(){let b=[1,2];return b.copyWithin(1,0)===b && b[1]===1;}";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 65536; options.steps = 120;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "partial", 7, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "hugeWork", 8, &result) == SB_SCRIPT_LIMIT); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    const char memory_source[] = "let a=Array(400);let i=0;while(i<200){a[i]=i;i++;}"
        "function work(){return a.copyWithin(200,0,200);}"
        "function intact(){return a.length===400 && a[0]===0 && a[199]===199;}";
    options = sb_script_defaults(); options.memory_bytes = 32768; options.steps = 1000000;
    assert(sb_script_realm_create(memory_source, strlen(memory_source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    assert(strstr(result.message, "memory limit exceeded")); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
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
    check("let a=[0,1,2,3,4];let r=a.copyWithin(1,0,4);r===a && a.length===5 && "
          "a[0]===0 && a[1]===0 && a[2]===1 && a[3]===2 && a[4]===3;");
    check("let a=Array(4);a[0]='a';a[2]=undefined;a.copyWithin(1,0,3);"
          "a[1]==='a' && a[2]===undefined && a.indexOf(undefined)===3 && a.length===4;");
    check("let a=[1,2,3,4];a.extra=7;a['copyWithin'](-2,-4,-2);"
          "a.join(',')==='1,2,1,2' && a.extra===7 && a.length===4;");
    check("let a=[1,2,3];a.copyWithin(0,1);a.join(',')==='2,3,3' && "
          "[1,2].copyWithin().join(',')==='1,2' && [1,2].copyWithin(Infinity,0).join(',')==='1,2' && "
          "['text'].copyWithin(0,0)[0]==='text';");
    check("let x={v:1};let a=[x,1,2];a.copyWithin('2.9',false,true);a[2]===x && a[0]===x;");
    check("let f=[1].copyWithin;try{f(0,1);}catch(e){e.name==='TypeError';}");
    const char *stress = "let o={v:3};let a=[o,1,2,3];let i=0;let ok=true;while(i<300){"
                         "a.copyWithin(1,0,1);let x=[i,{v:i}];if(a[1]!==o)ok=false;i++;}ok && a[0]===o;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 65536; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result); limits(); puts("array copyWithin passed");
}
