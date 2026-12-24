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

static void budget(void) {
    char source[6000];
    size_t used = (size_t)snprintf(source, sizeof source, "let s='");
    memset(source + used, 'a', 4000);
    used += 4000;
    used += (size_t)snprintf(source + used, sizeof source - used, "';let n='");
    memset(source + used, 'a', 500);
    used += 500;
    int n = snprintf(source + used, sizeof source - used,
                     "b';function work(){return s.includes(n);}function intact(){return s.length===4000;}");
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
    check("let s='abc';s.startsWith('ab') && s.endsWith('bc') && s.includes('b');");
    check("let s='abc';s.startsWith('bc',1) && s.endsWith('b',2) && s.includes('b',1) && !s.includes('b',2);");
    check("let s='abc';s.startsWith('',Infinity) && s.endsWith('',-Infinity) && s.includes('',Infinity) && "
          "s.endsWith('c',undefined) && !s.endsWith('c',null);");
    check("let s='abc';s.startsWith('a',NaN) && s.startsWith('b',3/2) && s['includes']('b','1') && "
          "s['endsWith']('b',true+true) && !s.startsWith('a',Infinity);");
    check("'undefined'.includes() && 'null'.startsWith(null) && 'true'.endsWith(true) && '12'.includes(12);");
    check("let s='🌙x';s.startsWith('\\udf19',1) && s.endsWith('\\ud83c',1) && s.includes('\\udf19',1) && "
          "!s.includes('\\ud83c',1) && s.includes('🌙');");
    check("let s='\\ud800x\\udc00';s.includes('\\ud800') && s.endsWith('\\udc00') && !s.includes('\\ud800x',1);");
    check("'a'.includes==='b'.includes && 'a'.includes!=='a'.startsWith;");
    check("let f='abc'.startsWith;try{f('a');}catch(e){e.name==='TypeError';}");
    check("let s='abc';try{s.includes('a',{});}catch(e){e.name==='TypeError';}");
    const char *stress =
        "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}return '🌙';}"
        "('A'+'🌙').includes(churn());";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    check("let i=0;while(i<1000){if(!'123'.includes(12)){throw 'bad';}i++;}i===1000;");
    budget();
    puts("string search passed");
    return 0;
}
