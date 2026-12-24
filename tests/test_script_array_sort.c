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

typedef struct { unsigned polls, stop; } cancellation;
static int cancel_poll(void *context) {
    cancellation *state = context;
    return state->stop && ++state->polls >= state->stop;
}
static double call(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN);
    double value = result.number;
    sb_script_result_dispose(&result);
    return value;
}

static void cancellation_sweep(void) {
    const char source[] = "let a;function reset(){a=['c',undefined,'a',,'b'];return true;}"
        "function work(){return a.sort();}"
        "function intact(){return a[0]==='c' && a[1]===undefined && a[2]==='a' && a[4]==='b';}"
        "function partial(){return a[0]==='a' && a[1]===undefined && a[2]==='a' && a[4]==='b';}"
        "function beforeDelete(){return a[0]==='a' && a[1]==='b' && a[2]==='c' && "
        "a[3]===undefined && a[4]==='b';}"
        "function sorted(){return a.length===5 && a[0]==='a' && a[1]==='b' && a[2]==='c' && "
        "a.indexOf(undefined)===3 && a.indexOf(undefined,4)===-1;}";
    cancellation state = {0};
    sb_script_options options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    unsigned unchanged = 0, partial = 0, before_delete = 0, successes = 0;
    for (unsigned poll = 1; poll < 1000; ++poll) {
        state.stop = 0; assert(call(realm, "reset") == 1);
        state.polls = 0; state.stop = poll;
        sb_script_status status = sb_script_realm_call(realm, "work", 4, &result);
        state.stop = 0;
        if (status == SB_SCRIPT_OK) {
            ++successes; sb_script_result_dispose(&result);
            assert(call(realm, "sorted") == 1); break;
        }
        assert(status == SB_SCRIPT_CANCELLED); sb_script_result_dispose(&result);
        unchanged += call(realm, "intact") == 1;
        partial += call(realm, "partial") == 1;
        before_delete += call(realm, "beforeDelete") == 1;
    }
    assert(unchanged && partial && before_delete && successes);
    assert(call(realm, "reset") == 1);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); assert(call(realm, "sorted") == 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

static void failure_keeps_input(void) {
    const char source[] = "let o={};let a=[3,o,2];let huge=Array(4294967295);"
        "function compare(){return a.sort();}function allocate(){return huge.sort();}"
        "function intact(){return a.length===3 && a[0]===3 && a[1]===o && a[2]===2 "
        "&& huge.length===4294967295;}";
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "compare", 7, &result) == SB_SCRIPT_TYPE);
    sb_script_result_dispose(&result);
    assert(call(realm, "intact") == 1);
    for (unsigned i = 0; i < 5; ++i) {
        assert(sb_script_realm_call(realm, "allocate", 8, &result) == SB_SCRIPT_LIMIT);
        sb_script_result_dispose(&result);
        assert(call(realm, "intact") == 1);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    /* The entry buffer fits, but the separate GC-root buffer does not.
     * Cleanup must not walk the uninitialized entry capacity. */
    const char allocation[] = "let a=Array(512);function work(){return a.sort();}"
                              "function intact(){return a.length===512 && a.indexOf(undefined)===-1;}";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 45000;
    assert(sb_script_realm_create(allocation, strlen(allocation), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    assert(result.memory_bytes > 32768 && strstr(result.message, "memory limit exceeded"));
    sb_script_result_dispose(&result);
    assert(call(realm, "intact") == 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    const char budget[] = "let a=[];let p='a'.repeat(512);let i=40;"
                          "while(i>0){a[40-i]=p+i;i--;}"
                          "function work(){return a.sort();}"
                          "function intact(){return a[0]===p+'40' && a[39]===p+'1';}";
    options = sb_script_defaults(); options.steps = 5000;
    assert(sb_script_realm_create(budget, strlen(budget), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (unsigned i = 0; i < 3; ++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "step limit exceeded"));
        sb_script_result_dispose(&result);
        assert(call(realm, "intact") == 1);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    check("let a=['c','a','b'];let b=a.sort();a===b && a.join('')==='abc';");
    check("let a=Array(6);a[1]=undefined;a[2]='b';a[4]='a';a[5]=undefined;"
          "let r=a['sort'](undefined);r===a && a.length===6 && a[0]==='a' && a[1]==='b' && "
          "a.indexOf(undefined)===2 && a.indexOf(undefined,3)===3 && a.indexOf(undefined,4)===-1;");
    check("let a=[1,'1',true,'true',null,'null',10,2];a.sort();"
          "a[0]===1 && a[1]==='1' && a[2]===10 && a[3]===2 && "
          "a[4]===null && a[5]==='null' && a[6]===true && a[7]==='true';");
    check("let a=['\\uE000','\\uD800','\\uD83D\\uDE00','a'];a.sort();"
          "a[0]==='a' && a[1]==='\\uD800' && a[2]==='\\uD83D\\uDE00' && a[3]==='\\uE000';");
    check("let o={v:7};let a=[undefined,o];a.sort();a[0]===o && a[1]===undefined;");
    check("let f=[1].sort;try{f();}catch(e){e.name==='TypeError';}");
    check("function cmp(a,b){return 0;}let a=['b','a'];try{a.sort(cmp);}catch(e){"
          "e.name==='TypeError' && a[0]==='b' && a[1]==='a';}");
    const char gc[] = "let a=[undefined,{v:7}];let i=0;while(i<1000){let g=[i,i,i];i++;}"
                      "a.sort();a[0].v===7 && a[1]===undefined;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 16384; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    failure_keeps_input();
    cancellation_sweep();
    puts("array sort passed");
}
