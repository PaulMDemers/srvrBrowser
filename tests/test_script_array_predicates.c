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
        "function no(v){return false;}function yes(v){return true;}"
        "function recurse(v){return [1].some(recurse);}function slow(v){while(true){n++;}}"
        "function work(){return huge.some(no);}function all(){return huge.every(yes);}"
        "function nested(){return [1].some(recurse);}function active(){return [1].every(slow);}"
        "function retry(){return [1,2].some(yes) && [1,2].every(yes);}";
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
int main(void) {
    check("function yes(v){return true;}function no(v){return false;}"
          "![].some(yes) && [].every(no) && !Array(4).some(yes) && Array(4).every(no);");
    check("let s='';let a=[0,,2,3];function f(v,i,x){s=s+i+':'+v+':'+(x===a)+';';return v;}"
          "let b=a.some(f);b && s==='0:0:true;2:2:true;';");
    check("let n=0;function f(v){n++;if(v===2)throw 'bad';return true;}"
          "[1,2].some(f) && n===1;");
    check("let n=0;function f(v){n++;if(v===2)throw 'bad';return false;}"
          "![1,2].every(f) && n===1;");
    check("function f(v){return v;}!([0,'',null,undefined,NaN].some(f)) && "
          "[1,'x',{}].every(f) && ![1,0].every(f);");
    check("let a=[1,,3];let s='';function f(v,i,x){s=s+i;if(i===0){x[1]=2;x.length=2;x[3]=4;}return false;}"
          "!a.some(f) && s==='01' && a.length===4;");
    check("function f(v){throw 'x';}try{[1].every(f);}catch(e){e==='x';}");
    check("function pred(v){return v>1;}function outer(v){return [v].some(pred);}"
          "[1,2].some(outer) && ![1,2].every(outer);");
    check("let a=[1];a[1]=[2];a.some(Array.isArray);");
    check("let a=[1];a[1]=[2];!a.every(Array.isArray);");
    check("try{[].some();}catch(e){e.name==='TypeError';}");
    check("function f(v){}try{[1].every(f,{});}catch(e){e.name==='TypeError';}");
    check("function f(v){}let m=[1].some;try{m(f);}catch(e){e.name==='TypeError';}");
    const char gc[] = "function f(v){let j=0;while(j<200){let x=[j,{v:j}];j++;}return v.v>0;}"
                      "[{v:1},{v:2},{v:3}].every(f);";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 16384; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits(); puts("array predicates passed");
}
