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

static void budget(void) {
    const char script[] = "let a=[1,2,3];function work(){let i=0;while(i<1000){a.at(-1);i++;}return true;}"
        "function intact(){return a.at(0)===1;}";
    sb_script_options options = sb_script_defaults();
    options.steps = 150;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    check("let a=['a','b','c'];a.at() === 'a' && a.at(1)==='b' && a.at(-1)==='c' && a.at(-3)==='a';");
    check("let a=[1,2,3];a.at(3)===undefined && a.at(-4)===undefined && a.at(Infinity)===undefined && a.at(-Infinity)===undefined;");
    check("let a=[1,2,3];a.at(3/2)===2 && a.at(-3/2)===3 && a.at(-0)===1 && a.at(NaN)===1;");
    check("let a=[1,2,3];a.at('1')===2 && a.at(true)===2 && a.at(null)===1 && a.at(undefined)===1 && a['at'](-1)===3;");
    check("let a=[,undefined,7];a.at(0)===undefined && a.at(1)===undefined && a.at(-1)===7;");
    check("let a=Array(4294967295);a[4294967294]=7;a.at(-1)===7 && a.at(4294967294)===7 && a.at(4294967295)===undefined;");
    check("let a=[];let b=[];a.at()===undefined && a.at===b.at;");
    check("let a=[];let f=a.at;try{f(0);}catch(e){e.name==='TypeError';}");
    check("let a=[];a.at=4;a.at===4 && a['at']===4;");
    check("let a=[1,2];function shrink(){a.length=1;return -1;}a.at(shrink())===1;");
    check("let a=[];try{a.at({});}catch(e){e.name==='TypeError';}");
    const char *stress = "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}}"
        "let x=[{v:7}].at(0);churn();x.v===7;";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    budget();
    puts("array at passed");
    return 0;
}
