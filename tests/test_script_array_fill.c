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
    return state->armed && ++state->polls >= 50;
}

static void limits(void) {
    const char source[] = "let a=Array(4294967295);function work(){a.fill('x');}"
                          "function partial(){return a.length===4294967295 && a[0]==='x' && a[100]===undefined;}"
                          "function partialMemory(){return a[0]==='x' && a[1000]===undefined;}";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 150;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    assert(result.message && strstr(result.message, "step limit exceeded"));
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "partial", 7, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    realm = NULL;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    assert(result.message && strstr(result.message, "memory limit exceeded"));
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "partialMemory", 13, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    cancellation state = {0};
    options = sb_script_defaults();
    options.cancelled = cancel_poll;
    options.context = &state;
    realm = NULL;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    state.armed = 1;
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result);
    state.armed = 0;
    assert(sb_script_realm_call(realm, "partial", 7, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    check("let a=Array(3);let r=a.fill('x');r===a && a.length===3 && a[0]==='x' && a[2]==='x';");
    check("let a=Array(3);a.fill();a.indexOf(undefined)===0 && a.length===3 && a[2]===undefined;");
    check("let o={v:1};let a=Array(3).fill(o);o.v=7;a[0]===a[2] && a[1].v===7;");
    check("let a=[0,1,2,3,4];a.fill('a',-3,-1);a.join() === '0,1,a,a,4';");
    check("let a=[0,1,2];a.fill('z',Infinity);let b=[0,1,2];b.fill('z',NaN,3/2);"
          "a.join()==='0,1,2' && b.join()==='z,1,2';");
    check("let a=[1,2];a['fill']('x',2,1)===a && a.join()==='1,2' && "
          "a.fill===([3]).fill && a.fill!==a.pop;");
    check("let a=[1,2,3];a.fill('x','1',undefined);a.join()==='1,x,x';");
    check("let a=[1];let f=a.fill;try{f(2);}catch(e){e.name==='TypeError';}");
    check("let a=[1];try{a.fill(2,{});}catch(e){e.name==='TypeError';}");
    const char *stress =
        "let o={v:'ok'};let a=Array(3).fill(o);let i=0;while(i<400){let t=[i,{v:i}];i++;}"
        "a[0]===o && a[2]===o && a[1].v==='ok';";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits();
    puts("array fill passed");
    return 0;
}
