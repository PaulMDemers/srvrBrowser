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
    const char source[] = "let huge=Array(4294967295);huge[4294967294]='end';let a=Array(400);"
        "function work(){return huge.with(-1,'x');}function memory(){return a.with(0,'x');}"
        "function intact(){return huge.length===4294967295 && huge[4294967294]==='end' && a.length===400;}"
        "function retry(){let b=[1,2].with(-1,3);return b[0]===1 && b[1]===3;}";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 65536; options.steps = 100;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int i = 0; i < 20; ++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    options.steps = 1000000; options.memory_bytes = 16384;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "memory", 6, &result) == SB_SCRIPT_LIMIT);
    assert(strstr(result.message, "memory limit exceeded")); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    cancellation state = {0}; options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); state.armed = 1;
    assert(sb_script_realm_call(realm, "memory", 6, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result); state.armed = 0;
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}
int main(void) {
    check("let a=[1,2,3];let b=a.with(-1,4);b!==a && Array.isArray(b) && b.length===3 && "
          "b[0]===1 && b[2]===4 && a[0]===1 && a[2]===3;");
    check("let a=Array(3);a[1]='x';let b=a.with(1,'y');a.indexOf(undefined)===-1 && "
          "b.indexOf(undefined)===0 && b[0]===undefined && b[1]==='y' && b[2]===undefined;");
    check("let o={v:7};let a=[1,2];let b=a['with'](0,o);b[0]===o && b[1]===2 && "
          "(b[0].v=9)===9 && o.v===9 && a[0]===1;");
    check("[1,2].with()[0]===undefined && [1,2].with(NaN,7)[0]===7 && "
          "[1,2].with(-0.1,7)[0]===7 && [1,2].with('1.9',7)[1]===7;");
    check("let a=[1,2];function shrink(){a.length=1;return -1;}let b=a.with(shrink(),7);"
          "b.length===1 && b[0]===7 && a[0]===1;");
    check("let n=0;try{[].with(0,1);}catch(e){if(e.name==='RangeError')n++;}"
          "try{[1].with(-2,1);}catch(e){if(e.name==='RangeError')n++;}"
          "try{[1].with(Infinity,1);}catch(e){if(e.name==='RangeError')n++;}n===3;");
    check("let f=[1].with;try{f(0,2);}catch(e){e.name==='TypeError';}");
    const char *stress = "let o={v:3};let a=[o,1,2,3];let i=0;let ok=true;while(i<300){let b=a.with(-1,o);"
                         "if(b[0]!==o || b[3]!==o)ok=false;i++;}ok && a[0]===o && a[3]===3;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 65536; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    const char *uncaught = "[1].with(1,2);";
    assert(sb_script_run(uncaught, strlen(uncaught), NULL, &result) == SB_SCRIPT_RANGE); sb_script_result_dispose(&result);
    limits(); puts("array with passed");
}
