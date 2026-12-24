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
    const char source[] = "let huge=Array(4294967295);huge[0]='x';let cycle=[];cycle[0]=cycle;"
        "function work(){return huge.flat();}function cyclic(){return cycle.flat(Infinity);}"
        "function intact(){return huge.length===4294967295 && huge[0]==='x' && cycle[0]===cycle;}"
        "function retry(){let b=[1,[2]].flat();return b[0]===1 && b[1]===2;}";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 65536; options.steps = 150;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int i=0;i<10;++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
        assert(sb_script_realm_call(realm, "cyclic", 6, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    cancellation state = {0}; options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); state.armed = 1;
    assert(sb_script_realm_call(realm, "cyclic", 6, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result); state.armed = 0;
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    const char memory_source[] = "let a=Array(100);let i=0;while(i<100){a[i]=i;i++;}"
        "function work(){return a.flat();}function intact(){return a.length===100 && a[99]===99;}";
    options = sb_script_defaults(); options.memory_bytes = 16384; options.steps = 1000000;
    assert(sb_script_realm_create(memory_source, strlen(memory_source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    assert(strstr(result.message, "memory limit exceeded")); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}
int main(void) {
    check("let a=[1,[2,[3]]];let b=a.flat();b!==a && Array.isArray(b) && b.length===3 && "
          "b[0]===1 && b[1]===2 && b[2]===a[1][1] && a[1][0]===2;");
    check("let a=Array(3);a[1]=undefined;a[2]=[1,Array(2)];let b=a.flat();"
          "b.length===3 && b.indexOf(undefined)===0 && b[1]===1 && Array.isArray(b[2]);");
    check("let x=[1];let a=[x];let b=a.flat(0);b[0]===x && a.flat(null)[0]===x && "
          "a.flat(-1)[0]===x && a.flat(NaN)[0]===x && a.flat(undefined)[0]===1;");
    check("let o={v:7};let a=[[[o]]];let b=a['flat']('2.9');b[0]===o && (b[0].v=9)===9 && "
          "a[0][0][0].v===9 && a.flat(Infinity)[0]===o;");
    check("let a=[];a[0]=a;let b=a.flat(2);b.length===1 && b[0]===a && a[0]===a;");
    check("let f=[1].flat;try{f();}catch(e){e.name==='TypeError';}");
    const char *deep = "let a=[7];let i=0;while(i<300){a=[a];i++;}let b=a.flat(Infinity);"
                       "b.length===1 && b[0]===7;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 131072; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(deep, strlen(deep), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    const char *gc = "let o={v:7};let a=[[o],[2]];let i=0;"
                     "while(i<1000){let garbage=[i,i,i];i++;}"
                     "let b=a.flat();b.length===2 && b[0]===o && b[1]===2 && o.v===7;";
    options.memory_bytes = 16384;
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result); limits(); puts("array flat passed");
}
