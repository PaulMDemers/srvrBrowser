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
    const char source[] = "let huge=Array(4294967295);let n=0;"
        "function add(a,v){return a+v;}function recurse(a,v){return [1,2].reduce(recurse);}"
        "function slow(a,v){while(true){n++;}}"
        "function work(){return huge.reduce(add);}function all(){return huge.reduceRight(add);}"
        "function nested(){return [1,2].reduce(recurse);}function active(){return [1,2].reduceRight(slow);}"
        "function retry(){return [1,2].reduce(add)===3 && [1,2].reduceRight(add)===3;}";
    sb_script_options options = sb_script_defaults(); options.steps = 300; options.call_depth = 16;
    sb_script_result result = {0}; sb_script_realm *realm = NULL;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (unsigned i = 0; i < 5; ++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
        assert(sb_script_realm_call(realm, "all", 3, &result) == SB_SCRIPT_LIMIT);
        sb_script_result_dispose(&result);
        assert(sb_script_realm_call(realm, "nested", 6, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "call depth exceeded")); sb_script_result_dispose(&result);
        assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
        sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    cancellation state = {0}; options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); state.armed = 1;
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result); state.polls = 0;
    assert(sb_script_realm_call(realm, "active", 6, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result); state.armed = 0;
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}
static void memory_cleanup(void) {
    const char source[] = "let a=[1,2];function f(a,v){return {v:v};}"
                          "function work(){return a.reduce(f,0);}function ping(){return a[0]===1;}";
    unsigned found = 0;
    for (size_t cap = 4096; cap <= 32768 && !found; cap += 256) {
        sb_script_options options = sb_script_defaults(); options.memory_bytes = cap;
        sb_script_realm *realm = NULL; sb_script_result result = {0};
        sb_script_status status = sb_script_realm_create(source, strlen(source), &options, &realm, &result);
        sb_script_result_dispose(&result);
        if (status != SB_SCRIPT_OK) continue;
        status = sb_script_realm_call(realm, "work", 4, &result);
        sb_script_result_dispose(&result);
        if (status == SB_SCRIPT_LIMIT &&
            sb_script_realm_call(realm, "ping", 4, &result) == SB_SCRIPT_OK && result.number == 1) {
            sb_script_result_dispose(&result);
            for (unsigned i = 0; i < 5; ++i) {
                assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
                sb_script_result_dispose(&result);
                assert(sb_script_realm_call(realm, "ping", 4, &result) == SB_SCRIPT_OK && result.number == 1);
                sb_script_result_dispose(&result);
            }
            found = 1;
        } else sb_script_result_dispose(&result);
        assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    }
    assert(found);
}
int main(void) {
    check("function add(a,v){return a+v;}[1,2,3].reduce(add)===6 && [1,2,3].reduce(add,10)===16;");
    check("function join(a,v){return a+v;}[1,2,3]['reduceRight'](join,'')==='321' && "
          "[1,2,3].reduce(join,'')==='123';");
    check("let s='';let a=[,2,,4];function f(acc,v,i,x){s=s+i+':'+v+':'+(x===a)+';';return acc+v;}"
          "a.reduce(f)===6 && s==='3:4:true;';");
    check("let s='';let a=[,2,,4];function f(acc,v,i){s=s+i;return acc+v;}"
          "a.reduceRight(f)===6 && s==='1';");
    check("let n=0;function f(a,v){n++;return a===undefined && v===7;}"
          "[7].reduce(f,undefined)===true && n===1;");
    check("let n=0;function f(a,v){n++;return 3;}let a=Array(3);a[1]=undefined;"
          "a.reduce(f)===undefined && n===0 && [].reduce(f,undefined)===undefined;");
    check("function f(a,v){return a;}try{Array(3).reduce(f);}catch(e){e.name==='TypeError';}");
    check("function f(a,v){return a;}try{[].reduceRight(f);}catch(e){e.name==='TypeError';}");
    check("let a=[1,,3];let s='';function f(acc,v,i,x){s=s+i;if(i===0){x[1]=2;x.length=2;x[3]=4;}return acc+v;}"
          "a.reduce(f,0)===3 && s==='01' && a.length===4;");
    check("let o={v:1};function f(a,v){a.v=a.v+v;return a;}let r=[2,3].reduce(f,o);r===o && o.v===6;");
    check("let s='';function f(a,v){s=s+v;if(v===2)throw 'x';return a;}"
          "try{[1,2,3].reduce(f,0);}catch(e){s=s+e;}s==='12x';");
    check("function sum(a,v){return a+v;}function outer(a,v){return a+[v,1].reduceRight(sum);}"
          "[1,2].reduce(outer,0)===5;");
    check("try{[].reduce();}catch(e){e.name==='TypeError';}");
    check("function f(a,v){}let m=[1].reduce;try{m(f);}catch(e){e.name==='TypeError';}");
    const char gc[] = "function f(a,v){let j=0;while(j<200){let x=[j,{v:j}];j++;}return {v:a.v+v};}"
                      "let o=[1,2,3].reduce(f,{v:0});o.v===6;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 16384; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits(); memory_cleanup(); puts("array reduce passed");
}
