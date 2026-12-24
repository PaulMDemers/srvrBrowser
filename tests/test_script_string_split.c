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
    char source[5000];
    size_t used = (size_t)snprintf(source, sizeof source, "let s='");
    memset(source + used, 'a', 4000);
    used += 4000;
    int n = snprintf(source + used, sizeof source - used,
                     "';function work(){return s.split('');}function intact(){return s.length===4000;}");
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

    options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    realm = NULL;
    assert(sb_script_realm_create(source, used, &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    assert(result.message && strstr(result.message, "memory limit exceeded"));
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

static void near_match_budget(void) {
    char source[6000];
    size_t used = (size_t)snprintf(source, sizeof source, "let s='");
    memset(source + used, 'a', 4000);
    used += 4000;
    used += (size_t)snprintf(source + used, sizeof source - used, "';let n='");
    memset(source + used, 'a', 500);
    used += 500;
    int n = snprintf(source + used, sizeof source - used,
                     "b';function work(){return s.split(n);}function intact(){return s.length===4000;}");
    assert(n > 0 && (size_t)n < sizeof source - used);
    used += (size_t)n;
    sb_script_options options = sb_script_defaults();
    options.steps = 1000;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(source, used, &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    assert(result.message && strstr(result.message, "step limit exceeded"));
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    check("let a='one two'.split(' ');Array.isArray(a) && a.length===2 && a[0]==='one' && a[1]==='two';");
    check("let a=',a,,b,'.split(',');a.length===5 && a[0]==='' && a[1]==='a' && a[2]==='' && "
          "a[3]==='b' && a[4]==='';");
    check("let a='aba--aba--'.split('--');a.length===3 && a[0]==='aba' && a[1]==='aba' && a[2]==='';");
    check("let a='abc'.split();let b=''.split(undefined);a.length===1 && a[0]==='abc' && b.length===1 && b[0]==='';");
    check("let a='🌙x'.split('');let b=''.split('');a.length===3 && a[0]==='\\ud83c' && a[1]==='\\udf19' && "
          "a[2]==='x' && b.length===0;");
    check("let a='a,b,c'.split(',',2);let b='a,b,c'.split(',',0);let c='abc'.split(undefined,0);"
          "a.length===2 && a[0]==='a' && a[1]==='b' && b.length===0 && c.length===0;");
    check("let a='a,b,c'.split(',',-1);let b='a,b,c'.split(',',4294967297);let c='abc'.split('',NaN);"
          "a.length===3 && b.length===1 && b[0]==='a' && c.length===0;");
    check("let a='1true2'.split(true);let b='a1b'.split(1);let c='abc'['split']('x');"
          "a.length===2 && a[0]==='1' && a[1]==='2' && b[1]==='b' && c[0]==='abc';");
    check("let a='abc'.split('');a[0]='x';let b='abc'.split('');a[0]==='x' && b[0]==='a' && 'a'.split==='b'.split;");
    check("let f='abc'.split;try{f('');}catch(e){e.name==='TypeError';}");
    check("let s='abc';try{s.split('',{});}catch(e){e.name==='TypeError';}");
    const char *stress =
        "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}return ' ';}"
        "let r=('red'+' blue').split(churn());r.length===2 && r[0]==='red' && r[1]==='blue';";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    budget();
    near_match_budget();
    puts("string split passed");
    return 0;
}
