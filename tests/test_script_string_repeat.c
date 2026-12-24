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
static void limits(void) {
    const char source[] = "function work(){return 'abc'.repeat(8000);}"
        "function huge(){return 'x'.repeat(1000000);}function intact(){return 'ab'.repeat(2)==='abab';}";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536; options.steps = 180;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int i = 0; i < 20; ++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_call(realm, "huge", 4, &result) == SB_SCRIPT_LIMIT);
    assert(strstr(result.message, "memory limit exceeded")); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    cancellation state = {0}; options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); state.armed = 1;
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result); state.armed = 0;
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}
int main(void) {
    check("'ab'.repeat(3)==='ababab' && 'ab'.repeat(0)==='' && ''.repeat(1e20)==='';");
    check("'a'.repeat()==='' && 'a'.repeat(undefined)==='' && 'a'.repeat(null)==='' && "
          "'a'.repeat(NaN)==='' && 'a'.repeat(-0.1)==='' && 'a'.repeat(true)==='a';");
    check("'a'.repeat('2.9')==='aa' && 'ab'['repeat'](2)==='abab' && 'a'.repeat==='b'.repeat;");
    check("'🌙'.repeat(2)==='🌙🌙' && '\\ud800'.repeat(2)==='\\ud800\\ud800' && "
          "'\\udc00'.repeat(2)==='\\udc00\\udc00';");
    check("let caught=0;try{'x'.repeat(-1);}catch(e){if(e.name==='RangeError')caught++;}"
          "try{'x'.repeat(Infinity);}catch(e){if(e.name==='RangeError')caught++;}"
          "try{'x'.repeat(-Infinity);}catch(e){if(e.name==='RangeError')caught++;}caught===3;");
    check("let f='x'.repeat;try{f(2);}catch(e){e.name==='TypeError';}");
    const char *stress = "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}return 2;}"
                         "('a'+'b').repeat(churn())==='abab';";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 65536; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    const char *uncaught = "'x'.repeat(-1);";
    assert(sb_script_run(uncaught, strlen(uncaught), NULL, &result) == SB_SCRIPT_RANGE);
    sb_script_result_dispose(&result);
    const char *unsupported = "'x'.repeat({});";
    assert(sb_script_run(unsupported, strlen(unsupported), NULL, &result) == SB_SCRIPT_TYPE);
    sb_script_result_dispose(&result);
    limits(); puts("string repeat passed");
}
