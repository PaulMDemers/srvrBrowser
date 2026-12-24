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
        "function recurse(v){return [1].findLast(recurse);}function slow(v){while(true){n++;}}"
        "function work(){return huge.findLast(no);}function all(){return huge.findLastIndex(no);}"
        "function nested(){return [1].findLast(recurse);}function active(){return [1].findLastIndex(slow);}"
        "function retry(){return [1,2].findLast(yes)===2 && [1,2].findLastIndex(yes)===1;}";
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
          "[].findLast(yes)===undefined && [].findLastIndex(yes)===-1 && [1].findLast(no)===undefined;");
    check("let s='';let a=[1,,3];function f(v,i,x){s=s+i+':'+v+':'+(x===a)+';';return v===undefined;}"
          "a.findLast(f)===undefined && s==='2:3:true;1:undefined:true;';");
    check("let s='';let a=Array(3);function f(v,i){s=s+i;return i===1;}"
          "a.findLastIndex(f)===1 && s==='21';");
    check("let a=[1,2,3];let s='';function f(v,i,x){s=s+i+':'+v+';';"
          "if(i===2){x.length=1;x[3]=9;}return false;}"
          "a.findLast(f)===undefined && s==='2:3;1:undefined;0:1;' && a.length===4;");
    check("let a=['first','original'];function f(v,i,x){x[i]='changed';return true;}"
          "a.findLast(f)==='original' && a[1]==='changed';");
    check("let o={v:7};let a=[o];function f(v,i,x){x[i]=null;v.v=8;return true;}"
          "a.findLast(f)===o && o.v===8 && a[0]===null;");
    check("let n=0;function f(v){n++;if(v===1)throw 'bad';return {};}"
          "[1,2].findLast(f)===2 && n===1;");
    check("function f(v){return v;}[3,null,'',0].findLastIndex(f)===0 && [0,''].findLast(f)===undefined;");
    check("function f(v){throw 'x';}try{[1].findLastIndex(f);}catch(e){e==='x';}");
    check("function pred(v){return v>1;}function outer(v){return [v].findLastIndex(pred)===0;}"
          "[1,2,3].findLast(outer)===3;");
    check("let a=[1];a[1]=[2];a.findLastIndex(Array.isArray)===1;");
    check("try{[].findLast();}catch(e){e.name==='TypeError';}");
    check("function f(v){}try{[1].findLastIndex(f,{});}catch(e){e.name==='TypeError';}");
    check("function f(v){}let m=[1].findLast;try{m(f);}catch(e){e.name==='TypeError';}");
    const char gc[] = "function f(v,i,a){a[i]=null;let j=0;while(j<300){let x=[j,{v:j}];j++;}return true;}"
                      "let o=[{v:7}].findLast(f);o.v===7;";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 16384; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits(); puts("array findLast passed");
}
