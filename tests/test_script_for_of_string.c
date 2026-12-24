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

static void limits(void) {
    const char source[] = "let s='a🌙b';function work(){while(true){for(const c of s){}}}"
                          "function intact(){return s==='a🌙b';}";
    sb_script_options options = sb_script_defaults();
    options.steps = 150;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN &&
           result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    cancellation state = {0};
    options = sb_script_defaults();
    options.cancelled = cancel_poll;
    options.context = &state;
    realm = NULL;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    state.armed = 1;
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result);
    state.armed = 0;
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN &&
           result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

static void linear(void) {
    size_t steps[2] = {0};
    for (size_t pass = 0; pass < 2; ++pass) {
        char source[512];
        size_t used = (size_t)snprintf(source, sizeof source, "let n=0;for(const c of '");
        size_t length = pass ? 256 : 128;
        memset(source + used, 'a', length);
        used += length;
        int n = snprintf(source + used, sizeof source - used, "'){n++;}n;");
        assert(n > 0 && (size_t)n < sizeof source - used);
        used += (size_t)n;
        sb_script_result result = {0};
        assert(sb_script_run(source, used, NULL, &result) == SB_SCRIPT_OK && result.kind == SB_SCRIPT_NUMBER &&
               result.number == (double)length);
        steps[pass] = result.steps;
        sb_script_result_dispose(&result);
    }
    assert(steps[1] > steps[0] && steps[1] <= 2 * steps[0] + 10);
    printf("string iteration: %zu and %zu steps\n", steps[0], steps[1]);
}

int main(void) {
    check("let a=[];for(const c of 'A🌙B'){a.push(c);}a.length===3 && a[0]==='A' && a[1]==='🌙' && a[1].length===2 && "
          "a[2]==='B';");
    check("let a=[];for(let c of '\\ud800x\\udc00\\ud83c\\udf19'){a.push(c);}"
          "a.length===4 && a[0]==='\\ud800' && a[1]==='x' && a[2]==='\\udc00' && a[3]==='🌙';");
    check("let n=0;for(const c of ''){n++;}n===0;");
    check("let a=[];for(const c of 'a\\0b'){a.push(c);}a.length===3 && a[1]==='\\0';");
    check("let a=[];for(const c of 'e\\u0301'){a.push(c);}a.length===2 && a[0]==='e' && a[1]==='\\u0301';");
    check("let s='ab';let result='';for(let c of s){result+=c;s='x';}result==='ab' && s==='x';");
    check("let result='';for(const c of 'abcde'){if(c==='b')continue;if(c==='e')break;result+=c;}result==='acd';");
    check("let n=0;for(let c of 'ab'){for(const d of 'xy'){n++;}}n===4;");
    const char *stress =
        "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}}"
        "function make(){return 'A'+'🌙'+'B';}let s='';for(const c of make()){churn();s+=c;}s==='A🌙B';";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    linear();
    limits();
    puts("string for-of passed");
    return 0;
}
