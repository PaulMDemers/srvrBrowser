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
    return state->armed && ++state->polls >= 50;
}

static void cancellation_test(void) {
    const char script[] =
        "let a=[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19];"
        "function work(){return a.concat(a,a);}function intact(){return a.length===20 && a[0]===0 && a[19]===19;}";
    cancellation state = {0};
    sb_script_options options = sb_script_defaults();
    options.cancelled = cancel_poll;
    options.context = &state;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    state.armed = 1;
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result);
    state.armed = 0;
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN &&
           result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_OK && result.kind == SB_SCRIPT_OBJECT);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

static void memory_limit(void) {
    const char script[] =
        "let a=[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19];"
        "function work(){return a.concat(a,a,a);}function intact(){return a.length===20 && a[0]===0 && a[19]===19;}";
    int saw_failure = 0, saw_success = 0;
    for (size_t memory = 1000; memory <= 100000 && !(saw_failure && saw_success); memory += 256) {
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
        status = sb_script_realm_call(realm, "work", 4, &result);
        if (status == SB_SCRIPT_LIMIT) {
            assert(result.message && strstr(result.message, "memory limit exceeded"));
            sb_script_result_dispose(&result);
            status = sb_script_realm_call(realm, "intact", 6, &result);
            if (status == SB_SCRIPT_OK) {
                assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
                saw_failure = 1;
            } else
                assert(status == SB_SCRIPT_LIMIT);
        } else {
            assert(status == SB_SCRIPT_OK && result.kind == SB_SCRIPT_OBJECT);
            saw_success = 1;
        }
        sb_script_result_dispose(&result);
        assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    }
    assert(saw_failure && saw_success);
}

static void budget(void) {
    const char source[] = "let a=[1,2,3];function work(){while(true){let b=a.concat(a);}}"
                          "function intact(){return a.length===3 && a[0]===1 && a[2]===3;}";
    sb_script_options options = sb_script_defaults();
    options.steps = 150;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN &&
           result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    check("let a=[1,,3];let b=[,5];let c=a.concat(b,undefined,[7,,]);"
          "Array.isArray(c) && c!==a && c!==b && c.length===8 && c[0]===1 && c[2]===3 && c[4]===5 && "
          "c.indexOf(undefined)===5 && c[6]===7 && c.slice(7).indexOf(undefined)===-1;");
    check("let a=[1,2];let b=a.concat();b!==a && b.length===2 && b[0]===1 && b[1]===2;");
    check("let a=[1];let b=a.concat('xy',null,true);b.length===4 && b[1]==='xy' && b[2]===null && b[3]===true;");
    check("let o={v:7};let nested=[o];let a=[nested];let b=a.concat([nested]);b.length===2 && b[0]===nested && "
          "b[1]===nested && b[0][0]===o;");
    check("let a=[1,2];let b=a.concat(a);b[0]=9;b.length===4 && b[2]===1 && a[0]===1;");
    check("let o={length:2};let a=[1].concat(o);a.length===2 && a[1]===o;");
    check("let a=[1];a['concat']([2])[1]===2;");
    check("let a=[];let f=a.concat;try{f();}catch(e){e.name==='TypeError';}");
    check("let a=[];a.concat=4;a.concat===4 && a['concat']===4;");
    check("let a=Array(4294967295);a[0]=1;a[4294967294]=2;let b=a.concat([]);"
          "b!==a && b.length===4294967295 && b[0]===1 && b[4294967294]===2;");
    check("let a=Array(4294967295);try{a.concat(1);}catch(e){e.name==='TypeError' && a.length===4294967295;}");
    check("let a=Array(4294967294);let b=a.concat(7);b.length===4294967295 && b[4294967294]===7;");
    const char *stress = "function make(i){return [{v:i},,3];}let i=0;let ok=true;"
                         "while(i<400){let a=make(i).concat([7]);if(a[0].v!==i || a[3]!==7)ok=false;i++;}ok;";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    const char *sparse = "let a=Array(4294967295);a[0]=1;a[4294967294]=2;let b=a.concat([]);"
                         "b.length===4294967295 && b[4294967294]===2;";
    options.steps = 150;
    assert(sb_script_run(sparse, strlen(sparse), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    budget();
    cancellation_test();
    memory_limit();
    puts("sparse array concat passed");
    return 0;
}
