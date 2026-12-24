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

typedef struct {
    int armed;
    unsigned polls;
} cancellation;
static int cancel_poll(void *context) {
    cancellation *state = context;
    return state->armed && ++state->polls >= 35;
}

static void limits(void) {
    const char script[] =
        "let a=[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19];"
        "function reverse(){return a.reverse();}function original(){return a[0]===0 && a[19]===19 && a.length===20;}"
        "function spin(){while(true){a.reverse();}}function intact(){return a[0]+a[19]===19 && a[1]+a[18]===19;}";
    cancellation state = {0};
    sb_script_options options = sb_script_defaults();
    options.steps = 100000;
    options.cancelled = cancel_poll;
    options.context = &state;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    state.armed = 1;
    assert(sb_script_realm_call(realm, "reverse", 7, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result);
    state.armed = 0;
    assert(sb_script_realm_call(realm, "original", 8, &result) == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN &&
           result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    options = sb_script_defaults();
    options.steps = 800;
    realm = NULL;
    assert(sb_script_realm_create(script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "spin", 4, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN &&
           result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

static void memory_limit(void) {
    const char script[] = "let a=[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19];"
                          "function reverse(){return a.reverse();}function original(){return a[0]===0 && a[19]===19;}";
    int saw_failure = 0, saw_success = 0;
    for (size_t memory = 1000; memory <= 80000 && !(saw_failure && saw_success); memory += 256) {
        sb_script_options options = sb_script_defaults();
        options.memory_bytes = memory;
        options.steps = 1000000;
        sb_script_realm *realm = NULL;
        sb_script_result result = {0};
        sb_script_status status = sb_script_realm_create(script, strlen(script), &options, &realm, &result);
        sb_script_result_dispose(&result);
        if (status == SB_SCRIPT_LIMIT)
            continue;
        assert(status == SB_SCRIPT_OK);
        status = sb_script_realm_call(realm, "reverse", 7, &result);
        if (status == SB_SCRIPT_LIMIT) {
            assert(result.message && strstr(result.message, "memory limit exceeded"));
            size_t call_offset = (size_t)(strstr(script, ".reverse()") - script) + strlen(".reverse");
            assert(result.offset == call_offset);
            sb_script_result_dispose(&result);
            sb_script_status check_status = sb_script_realm_call(realm, "original", 8, &result);
            if (check_status == SB_SCRIPT_OK) {
                assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
                saw_failure = 1;
            } else {
                assert(check_status == SB_SCRIPT_LIMIT);
            }
        } else {
            assert(status == SB_SCRIPT_OK);
            saw_success = 1;
        }
        sb_script_result_dispose(&result);
        assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    }
    assert(saw_failure && saw_success);
}

int main(void) {
    check("let a=[1,2,3];let b=a.reverse();b===a && a.length===3 && a[0]===3 && a[1]===2 && a[2]===1;");
    check("let a=[,undefined,2];a.reverse();a.length===3 && a[0]===2 && a[1]===undefined && a.indexOf(undefined)===1 "
          "&& a.slice(2).indexOf(undefined)===-1;");
    check("let a=[undefined,,];a.reverse();a.length===2 && a.indexOf(undefined)===1;");
    check("let a=Array(4294967295);a[0]='a';a[4294967294]='z';a.reverse();a.length===4294967295 && a[0]==='z' && "
          "a[4294967294]==='a';");
    check("let a=[1,2];a.foo=7;a['01']=8;a['4294967295']=9;a['reverse']();a[0]===2 && a[1]===1 && a.foo===7 && "
          "a['01']===8 && a['4294967295']===9;");
    check("let a=[];a.reverse()===a && a.length===0 && [4].reverse()[0]===4;");
    check("let a=[];let f=a.reverse;try{f();}catch(e){e.name==='TypeError';}");
    check("let a=[];a.reverse=4;a.reverse===4 && a['reverse']===4;");
    check("let a=[];a.push(a);a.reverse()===a && a[0]===a;");
    const char *stress =
        "let o={v:7};let a=[o,,3];let i=0;while(i<400){a.reverse();i++;}a[0]===o && a[0].v===7 && a[2]===3;";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    const char *rooted = "function make(i){return [{v:i},,3];}let i=0;let ok=true;"
                         "while(i<500){let a=make(i).reverse();if(a[2].v!==i)ok=false;i++;}ok;";
    assert(sb_script_run(rooted, strlen(rooted), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    const char *sparse = "let a=Array(4294967295);a[0]=1;a[4294967294]=2;"
                         "a.reverse();a[0]===2 && a[4294967294]===1;";
    options.steps = 150;
    assert(sb_script_run(sparse, strlen(sparse), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits();
    memory_limit();
    puts("sparse array reverse passed");
    return 0;
}
