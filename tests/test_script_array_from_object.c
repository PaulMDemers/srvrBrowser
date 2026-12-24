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
    const char source[] = "let o={length:4294967295,'0':'x'};"
        "function map(v){return v;}"
        "function plain(){return Array.from(o);}"
        "function mapped(){return Array.from(o,map);}"
        "function retry(){return Array.from({length:1,'0':7})[0]===7;}";
    sb_script_options options = sb_script_defaults();
    options.steps = 300;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int i = 0; i < 3; ++i) {
        assert(sb_script_realm_call(realm, "plain", 5, &result) == SB_SCRIPT_LIMIT);
        sb_script_result_dispose(&result);
        assert(sb_script_realm_call(realm, "mapped", 6, &result) == SB_SCRIPT_LIMIT);
        sb_script_result_dispose(&result);
        assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
        sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    cancellation state = {0};
    options = sb_script_defaults();
    options.cancelled = cancel_poll;
    options.context = &state;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    state.armed = 1;
    assert(sb_script_realm_call(realm, "mapped", 6, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result);
    state.armed = 0;
    assert(sb_script_realm_call(realm, "retry", 5, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

static void memory_cleanup(void) {
    const char source[] = "let o={length:2,'0':1,'1':2};function map(v){return {v:v};}"
                          "function work(){return Array.from(o,map);}"
                          "function ping(){return o[0]===1;}";
    int found = 0;
    for (size_t cap = 4096; cap <= 32768 && !found; cap += 256) {
        sb_script_options options = sb_script_defaults();
        options.memory_bytes = cap;
        sb_script_realm *realm = NULL;
        sb_script_result result = {0};
        sb_script_status status = sb_script_realm_create(source, strlen(source), &options, &realm, &result);
        sb_script_result_dispose(&result);
        if (status != SB_SCRIPT_OK) continue;
        status = sb_script_realm_call(realm, "work", 4, &result);
        sb_script_result_dispose(&result);
        if (status == SB_SCRIPT_LIMIT &&
            sb_script_realm_call(realm, "ping", 4, &result) == SB_SCRIPT_OK && result.number == 1) {
            sb_script_result_dispose(&result);
            found = 1;
        } else {
            sb_script_result_dispose(&result);
        }
        assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    }
    assert(found);
}

int main(void) {
    check("Array.from(0).length===0 && Array.from(42).length===0 && "
          "Array.from(true).length===0 && Array.from(false).length===0;");
    check("let n=0;function f(v,i){n++;return v;}"
          "Array.from(5,f).length===0 && Array.from(true,f).length===0 && n===0;");
    check("let n=0;function f(v){n++;return v;}"
          "try{Array.from(null,f);}catch(e){n=n+1;}"
          "try{Array.from(undefined,f);}catch(e){n=n+1;}n===2;");
    check("let n=0;try{Array.from(null);}catch(e){if(e.name==='TypeError')n++;}"
          "try{Array.from(undefined);}catch(e){if(e.name==='TypeError')n++;}n===2;");
    check("try{Array.from(5,null);}catch(e){e.name==='TypeError';}");
    check("Array.from({}).length===0;");
    check("let a=Array.from({length:3,'0':'a','2':'c'});"
          "a.length===3 && a[0]==='a' && a[1]===undefined && a[2]==='c' && a.indexOf(undefined)===1;");
    check("Array.from({length:'2.9','0':4,'1':5,'2':6}).join(',')==='4,5';");
    check("Array.from({length:'0x2','0':'a','1':'b'}).join('')==='ab';");
    check("Array.from({length:'  2.9  ','0':'a','1':'b'}).join('')==='ab' && "
          "Array.from({length:'   '}).length===0 && Array.from({length:'-Infinity'}).length===0 && "
          "Array.from({length:'NaN'}).length===0;");
    check("try{Array.from({length:'Infinity'});}catch(e){e.name==='RangeError';}");
    check("Array.from({length:true,'0':'x'}).join('')==='x' && "
          "Array.from({length:null}).length===0 && Array.from({length:-3}).length===0 && "
          "Array.from({length:'abc'}).length===0;");
    check("let o={length:3,'0':'a','1':'b','2':'c'};let seen='';"
          "function f(v,i){seen=seen+i+v;if(i===0){o[1]='x';o.length=1;}return v;}"
          "let a=Array.from(o,f);seen==='0a1x2c' && a.join('')==='axc';");
    check("let seen='';function f(v,i){seen=seen+i;return v;}"
          "let a=Array.from({length:2,'1':'x'},f);seen==='01' && a[0]===undefined && a[1]==='x';");
    check("try{Array.from({length:4294967296});}catch(e){e.name==='RangeError';}");
    check("try{Array.from({length:1},null);}catch(e){e.name==='TypeError';}");
    check("let seen='';function f(v,i){seen=seen+i;if(i===1)throw 'x';return v;}"
          "try{Array.from({length:3},f);}catch(e){seen=seen+e;}seen==='01x';");
    check("try{Array.from({length:4294967296},null);}catch(e){e.name==='TypeError';}");
    check("function f(v,i){let j=0;while(j<200){let x=[j,{v:j}];j++;}return {v:v};}"
          "let a=Array.from({length:2,'0':4,'1':5},f);a[0].v===4 && a[1].v===5;");
    const char gc[] = "function f(v){let j=0;while(j<200){let x=[j,{v:j}];j++;}return {v:v};}"
                      "let a=Array.from({length:2,'0':4,'1':5},f);a[0].v===4 && a[1].v===5;";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 16384;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    const char unsupported[] = "Array.from({length:{}});";
    assert(sb_script_run(unsupported, strlen(unsupported), NULL, &result) == SB_SCRIPT_TYPE);
    sb_script_result_dispose(&result);
    const char invalid_mapper[] = "Array.from(null,null);";
    assert(sb_script_run(invalid_mapper, strlen(invalid_mapper), NULL, &result) == SB_SCRIPT_TYPE);
    assert(strstr(result.message, "callback is not callable"));
    sb_script_result_dispose(&result);
    limits();
    memory_cleanup();
    puts("Array.from plain array-like objects passed");
    return 0;
}
