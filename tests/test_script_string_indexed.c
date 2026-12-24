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
    unsigned polls, threshold;
} cancellation;

static int cancel_poll(void *context) {
    cancellation *state = context;
    return state->armed && ++state->polls >= state->threshold;
}

static void budget(void) {
    char source[5000];
    size_t used = (size_t)snprintf(source, sizeof source, "let s='");
    memset(source + used, 'a', 4000);
    used += 4000;
    int n = snprintf(source + used, sizeof source - used,
                     "';function work(){while(true){let x=s[0];}}function intact(){return s['length']===4000;}");
    assert(n > 0 && (size_t)n < sizeof source - used);
    used += (size_t)n;
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 500;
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

    cancellation state = {.threshold = 50};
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
    check("let s='abc';s[0]==='a' && s['1']==='b' && s['length']===3 && s[3]===undefined;");
    check("let s='🌙x';s[0]==='\\ud83c' && s[1]==='\\udf19' && s[2]==='x' && s['length']===3;");
    check("let s='abc';s[-0]==='a' && s[1+1]==='c' && s['0']==='a' && s[9]===undefined && s[-1]===undefined;");
    check("let s='abc';s['01']===undefined && s['-0']===undefined && s['1.0']===undefined && "
          "s['1e0']===undefined && s[3/2]===undefined && s[Infinity]===undefined && s[1e30]===undefined && s['']===undefined && s['9999999999999999999999999999999999999']===undefined;");
    check("let s='abc';s[null]===undefined && s[true]===undefined && s[NaN]===undefined && s['missing']===undefined && "
          "s['trim']()==='abc' && s['replace']('a','x')==='xbc';");
    check("let s='\\ud800x\\udc00';s[0]==='\\ud800' && s[2]==='\\udc00' && ''[0]===undefined;");
    const char *stress =
        "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}return 1;}"
        "('A'+'🌙')[churn()]==='\\ud83c';";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    const char *write = "let s='abc';s[0]='z';";
    assert(sb_script_run(write, strlen(write), NULL, &result) == SB_SCRIPT_TYPE);
    sb_script_result_dispose(&result);
    const char *prototype = "'abc'['__proto__'];";
    assert(sb_script_run(prototype, strlen(prototype), NULL, &result) == SB_SCRIPT_TYPE);
    sb_script_result_dispose(&result);
    budget();
    puts("string indexed reads passed");
    return 0;
}
