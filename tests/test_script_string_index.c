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
    char source[6000];
    size_t used = (size_t)snprintf(source, sizeof source, "let s='");
    memset(source + used, 'a', 4000);
    used += 4000;
    used += (size_t)snprintf(source + used, sizeof source - used, "';let n='");
    memset(source + used, 'a', 500);
    used += 500;
    int n = snprintf(source + used, sizeof source - used,
                     "b';function work(){return s.%s(n);}function intact(){return s.length===4000;}", method);
    assert(n > 0 && (size_t)n < sizeof source - used);
    used += (size_t)n;
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 262144;
    options.steps = 1000;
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
    check("let s='ababa';s.indexOf('ba')===1 && s.lastIndexOf('ba')===3;");
    check("let s='ababa';s.indexOf('ba',2)===3 && s.lastIndexOf('ba',2)===1 && s.indexOf('z')===-1;");
    check("let s='ababa';s.indexOf('a',undefined)===0 && s.lastIndexOf('a',undefined)===4 && "
          "s.indexOf('a',NaN)===0 && s.lastIndexOf('a',NaN)===4;");
    check("let s='ababa';s.indexOf('a',Infinity)===-1 && s.lastIndexOf('a',Infinity)===4 && "
          "s.indexOf('a',-Infinity)===0 && s.lastIndexOf('a',-Infinity)===0;");
    check("let s='ababa';s.indexOf('',Infinity)===5 && s.lastIndexOf('',Infinity)===5 && "
          "s.indexOf('',-1)===0 && s.lastIndexOf('',-1)===0 && s.lastIndexOf('',3/2)===1;");
    check("let s='🌙x🌙';s.indexOf('\\udf19')===1 && s.lastIndexOf('\\udf19')===4 && "
          "s.indexOf('🌙',1)===3 && s.lastIndexOf('🌙',2)===0;");
    check("let s='ababa';s['indexOf']('ba','2')===3 && s['lastIndexOf']('a',null)===0 && "
          "s.lastIndexOf('a',true)===0 && s.lastIndexOf('abcdef')===-1;");
    check("'undefined'.indexOf()===0 && 'true'.lastIndexOf(true)===0 && '12'.indexOf(12)===0;");
    check("'a'.indexOf==='b'.indexOf && 'a'.indexOf!=='a'.lastIndexOf;");
    check("let f='abc'.indexOf;try{f('a');}catch(e){e.name==='TypeError';}");
    check("let s='abc';try{s.lastIndexOf('a',{});}catch(e){e.name==='TypeError';}");
    const char *stress =
        "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}return '🌙';}"
        "('A'+'🌙').indexOf(churn())===1 && ('A'+'🌙').lastIndexOf(churn())===1;";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    check("let i=0;while(i<1000){if('123'.indexOf(12)!==0){throw 'bad';}i++;}i===1000;");
    budget("indexOf");
    budget("lastIndexOf");
    puts("string index search passed");
    return 0;
}
