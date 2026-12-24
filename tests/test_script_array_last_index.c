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
    const char source[] = "let a=Array(4294967295);a[0]='x';function work(){return a.lastIndexOf('x');}"
                          "function intact(){return a[0]==='x' && a.length===4294967295;}";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 150;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int i = 0; i < 20; ++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(result.message && strstr(result.message, "step limit exceeded"));
        sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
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
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    check("let a=[1,2,1];a.lastIndexOf(1)===2 && a.lastIndexOf(1,1)===0;");
    check("let a=[1,2,1];a.lastIndexOf(1,undefined)===0 && a.lastIndexOf(1,NaN)===0 && "
          "a.lastIndexOf(1,Infinity)===2 && a.lastIndexOf(1,-Infinity)===-1;");
    check("let a=[1,2,1];a.lastIndexOf(1,-2)===0 && a.lastIndexOf(1,-4)===-1 && "
          "a.lastIndexOf(1,3/2)===0 && a.lastIndexOf(1,'1')===0;");
    check("let a=Array(4);a[1]=undefined;let b=Array(4);a.lastIndexOf(undefined)===1 && "
          "b.lastIndexOf(undefined)===-1 && b.includes(undefined) && b.indexOf(undefined)===-1;");
    check("let a=[NaN,0,-0];a.lastIndexOf(NaN)===-1 && a.lastIndexOf(0)===2 && a.lastIndexOf(-0)===2;");
    check("let o={v:1};let a=[o,{v:1},o];a.lastIndexOf(o)===2 && a['lastIndexOf'](o,1)===0 && "
          "a.lastIndexOf===([0]).lastIndexOf && a.lastIndexOf!==a.indexOf;");
    check("[].lastIndexOf(1,{})===-1;");
    check("let a=[1];let f=a.lastIndexOf;try{f(1);}catch(e){e.name==='TypeError';}");
    check("let a=[1];try{a.lastIndexOf(1,{});}catch(e){e.name==='TypeError';}");
    const char *stress =
        "let o={v:'ok'};let a=[o,2,o];let i=0;while(i<400){let t=[i,{v:i}];i++;}"
        "a.lastIndexOf(o)===2 && a[2].v==='ok';";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits();
    puts("array lastIndexOf passed");
    return 0;
}
