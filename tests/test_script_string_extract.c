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

static void budget(const char *method) {
    char source[5000];
    size_t used = (size_t)snprintf(source, sizeof source, "let s='");
    memset(source + used, 'a', 4000);
    used += 4000;
    int n = snprintf(source + used, sizeof source - used,
                     "';function work(){while(true){let x=s.%s();}}function intact(){return s.length===4000;}", method);
    assert(n > 0 && (size_t)n < sizeof source - used);
    used += (size_t)n;
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 200;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(source, used, &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int i = 0; i < 20; ++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(result.message && strstr(result.message, "step limit exceeded"));
        sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    cancellation state = {0};
    options = sb_script_defaults();
    options.cancelled = cancel_poll;
    options.context = &state;
    realm = NULL;
    assert(sb_script_realm_create(source, used, &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    state.armed = 1;
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result);
    state.armed = 0;
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    check("let s='abc';s.slice(1)==='bc' && s.substring(1)==='bc' && s.charAt(1)==='b' && s.charCodeAt(1)===98;");
    check("let s='abcde';s.slice(1,3)==='bc' && s.slice(-3,-1)==='cd' && s.slice(4,1)==='';");
    check("let s='abcde';s.substring(4,1)==='bcd' && s.substring(-2,2)==='ab' && s.substring(3,-1)==='abc';");
    check("let s='abc';s.slice(-Infinity,Infinity)==='abc' && s.slice(Infinity)==='' && "
          "s.substring(Infinity,-Infinity)==='abc' && s.substring(NaN,undefined)==='abc';");
    check("let s='abc';s.slice('1',null)==='' && s.substring(true,'2')==='b' && s.slice(3/2,5/2)==='b';");
    check("let s='abcde';s.substr(-3,2)==='cd' && s.substr(-Infinity,2)==='ab' && "
          "s.substr(Infinity)==='' && s.substr(1,Infinity)==='bcde' && s.substr(1,-1)==='';");
    check("let s='abcde';s['substr'](true,'2.9')==='bc' && s.substr(NaN,undefined)==='abcde' && "
          "s.substr(3/2,5/2)==='bc' && s.substr(1,null)==='';");
    check("let s='🌙x';s.substr(0,1)==='\\ud83c' && s.substr(1,1)==='\\udf19' && s.substr(-1)==='x';");
    check("let f='abc'.substr;try{f(0);}catch(e){e.name==='TypeError';}");
    check("let s='🌙x';s.length===3 && s.slice(0,1)==='\\ud83c' && s.substring(1,2)==='\\udf19' && "
          "s.charAt(1)==='\\udf19' && s.charCodeAt(0)===55356 && s.charCodeAt(1)===57113;");
    check("let s='abc';s.charAt() === 'a' && s.charAt(-1)==='' && s.charAt(Infinity)==='' && "
          "s.charCodeAt(-1)!==s.charCodeAt(-1) && s.charCodeAt(3)!==s.charCodeAt(3);");
    check("let s='abc';s['slice'](1)==='bc' && s['substring'](2,1)==='b' && s['charAt'](true)==='b' && "
          "s['charCodeAt'](NaN)===97 && s.indexOf('b')===1 && s['includes']('b');");
    check("'a'.slice==='b'.slice && 'a'.slice!=='a'.substring;");
    check("let f='abc'.slice;try{f(0);}catch(e){e.name==='TypeError';}");
    check("let s='abc';try{s.substring(0,{});}catch(e){e.name==='TypeError';}");
    const char *stress =
        "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}return 1;}"
        "('A'+'🌙').slice(churn())==='🌙' && ('ab'+'c').charAt(churn())==='b';";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    budget("slice");
    budget("substring");
    budget("substr");
    puts("string extraction passed");
    return 0;
}
