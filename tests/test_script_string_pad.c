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
    return state->armed && ++state->polls >= 50;
}

static void limits(const char *method) {
    char source[512];
    int n = snprintf(source, sizeof source,
                     "function work(){while(true){let x='a'.%s(4000,'x');}}"
                     "function huge(){return 'a'.%s(1000000,'x');}function intact(){return true;}", method, method);
    assert(n > 0 && (size_t)n < sizeof source);
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 100;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(source, (size_t)n, &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int i = 0; i < 20; ++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(result.message && strstr(result.message, "step limit exceeded"));
        sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_call(realm, "huge", 4, &result) == SB_SCRIPT_LIMIT);
    assert(result.message && strstr(result.message, "memory limit exceeded"));
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    cancellation state = {0};
    options = sb_script_defaults();
    options.cancelled = cancel_poll;
    options.context = &state;
    realm = NULL;
    assert(sb_script_realm_create(source, (size_t)n, &options, &realm, &result) == SB_SCRIPT_OK);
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
    check("'x'.padStart(3,'a')==='aax' && 'x'.padEnd(3,'a')==='xaa';");
    check("'x'.padStart(6,'abc')==='abcabx' && 'x'.padEnd(6,'abc')==='xabcab';");
    check("'x'.padStart(3)==='  x' && 'x'.padEnd(3,undefined)==='x  ' && 'x'.padStart(-1,'a')==='x' && "
          "'x'.padEnd(NaN,'a')==='x' && 'x'.padStart(Infinity,'')==='x';");
    check("'x'.padEnd(3,null)==='xnu' && 'x'.padStart('3',true)==='trx' && 'x'.padEnd(3/2,'a')==='x';");
    check("'x'.padStart(2,'🌙')==='\\ud83cx' && '🌙'.padEnd(3,'y')==='🌙y' && "
          "'\\ud800'.padEnd(2,'\\udc00')==='\\ud800\\udc00';");
    check("'abc'.padStart(1,{})==='abc' && 'x'['padEnd'](3,'a')==='xaa' && "
          "'x'.padStart==='y'.padStart && 'x'.padStart!=='x'.padEnd;");
    check("let f='x'.padStart;try{f(3,'a');}catch(e){e.name==='TypeError';}");
    const char *stress =
        "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}return 'ab';}"
        "(''+'x').padStart(4,churn())==='abax';";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limits("padStart");
    limits("padEnd");
    puts("string padding passed");
    return 0;
}
