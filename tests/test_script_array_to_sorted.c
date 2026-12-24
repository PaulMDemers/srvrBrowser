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
    const char source[] = "let a=[];let prefix='a'.repeat(512);let i=40;while(i>0){a[40-i]=prefix+i;i--;}let huge=Array(4294967295);"
        "function work(){return a.toSorted();}function big(){return huge.toSorted();}"
        "function intact(){return a.length===40 && a[0]===prefix+'40' && a[39]===prefix+'1' && huge.length===4294967295;}"
        "function retry(){return [2,1].toSorted()[0]===1;}";
    sb_script_options options = sb_script_defaults();
    options.steps = 5000;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int i = 0; i < 5; ++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "step limit exceeded"));
        sb_script_result_dispose(&result);
        assert(sb_script_realm_call(realm, "big", 3, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "memory limit exceeded"));
        sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    cancellation state = {0};
    options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); state.armed = 1;
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result); state.armed = 0;
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    check("let a=['z','a','b'];let b=a.toSorted();b!==a && b.join('')==='abz' && a.join('')==='zab';");
    check("let a=Array(5);a[0]=undefined;a[2]='b';a[4]='a';let b=a['toSorted'](undefined);"
          "b.length===5 && b[0]==='a' && b[1]==='b' && b.indexOf(undefined)===2 && "
          "b.indexOf(undefined,4)===4 && a.indexOf(undefined)===0;");
    check("let a=[1,'1',true,'true',null,'null',10,2];let b=a.toSorted();"
          "b[0]===1 && b[1]==='1' && b[2]===10 && b[3]===2 && "
          "b[4]===null && b[5]==='null' && b[6]===true && b[7]==='true';");
    check("let a=['\\uE000','\\uD800','\\uD83D\\uDE00','a','aa'];let b=a.toSorted();"
          "b[0]==='a' && b[1]==='aa' && b[2]==='\\uD800' && b[3]==='\\uD83D\\uDE00' && b[4]==='\\uE000';");
    check("let o={};let b=[undefined,o].toSorted();b[0]===o && b[1]===undefined && [o].toSorted()[0]===o;");
    check("let f=[1].toSorted;try{f();}catch(e){e.name==='TypeError';}");
    check("function cmp(a,b){return 0;}try{[1].toSorted(cmp);}catch(e){e.name==='TypeError';}");
    check("try{[1].toSorted(null);}catch(e){e.name==='TypeError';}");
    const char unsupported[] = "[{},{}].toSorted();";
    sb_script_result bad = {0};
    assert(sb_script_run(unsupported, strlen(unsupported), NULL, &bad) == SB_SCRIPT_TYPE);
    sb_script_result_dispose(&bad);
    const char fractional[] = "[1.5,2].toSorted();";
    assert(sb_script_run(fractional, strlen(fractional), NULL, &bad) == SB_SCRIPT_TYPE);
    sb_script_result_dispose(&bad);
    const char gc[] = "let i=0;while(i<1000){let garbage=[i,i,i];i++;}"
                      "let a=['z','a','q'];let b=a.toSorted();b.join('')==='aqz' && a[0]==='z';";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 16384; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits();
    puts("array toSorted passed");
}
