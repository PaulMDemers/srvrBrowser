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
/* Pairs start at odd unit offsets. A scanner that charges only on i % 64
 * but advances i by two for a pair can accidentally skip every later poll. */
static void pair_budget(void) {
    char source[17000]; size_t used = (size_t)snprintf(source, sizeof source, "let s='x");
    for (int i=0;i<4000;++i) { memcpy(source+used, "🌙", 4); used += 4; }
    int n = snprintf(source+used, sizeof source-used,
                     "';function work(){return s.isWellFormed() && s.isWellFormed();}"
                     "function intact(){return s.length===8001;}");
    assert(n > 0 && (size_t)n < sizeof source-used); used += (size_t)n;
    sb_script_options options = sb_script_defaults(); options.steps = 200;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(source, used, &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}
static void limits(void) {
    char source[18000]; size_t used = (size_t)snprintf(source, sizeof source, "let s='");
    memset(source+used, 'a', 16000); used += 16000;
    int n = snprintf(source+used, sizeof source-used, "\\ud800';function scan(){while(true){s.isWellFormed();}}"
        "function work(){while(true){let x=s.toWellFormed();}}function intact(){return s.length===16001;}");
    assert(n > 0 && (size_t)n < sizeof source-used); used += (size_t)n;
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 131072; options.steps = 1000;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(source, used, &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int i=0;i<10;++i) {
        assert(sb_script_realm_call(realm, "scan", 4, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    options = sb_script_defaults(); options.memory_bytes = 65536;
    assert(sb_script_realm_create(source, used, &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    assert(strstr(result.message, "memory limit exceeded")); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    char early[18000]; size_t early_used = (size_t)snprintf(early, sizeof early, "let s='\\ud800");
    memset(early+early_used, 'a', 16000); early_used += 16000;
    n = snprintf(early+early_used, sizeof early-early_used,
                 "';function work(){return s.toWellFormed();}function intact(){return s.length===16001;}");
    assert(n > 0 && (size_t)n < sizeof early-early_used); early_used += (size_t)n;
    cancellation state = {0}; options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    assert(sb_script_realm_create(early, early_used, &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); state.armed = 1;
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED); sb_script_result_dispose(&result);
    state.armed = 0;
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}
int main(void) {
    check("''.isWellFormed() && 'abc'.isWellFormed() && '🌙'.isWellFormed() && '\\u0000'.isWellFormed();");
    check("!'\\ud800'.isWellFormed() && !'\\udc00'.isWellFormed() && '\\ud800\\udc00'.isWellFormed();");
    check("'\\ud800x\\udc00'.toWellFormed()==='\\ufffdx\\ufffd' && "
          "'\\ud800\\ud800\\udc00\\udc00'.toWellFormed()==='\\ufffd\\ud800\\udc00\\ufffd';");
    check("'🌙x'.toWellFormed()==='🌙x' && 'x'['isWellFormed']() && "
          "'\\ud800'['toWellFormed']()==='\\ufffd' && 'x'.toWellFormed==='y'.toWellFormed;");
    check("let s='a'.repeat(63)+'\\ud800\\udc00';s.isWellFormed() && "
          "(s+'\\ud800').toWellFormed()===s+'\\ufffd';");
    check("let f='x'.toWellFormed;try{f();}catch(e){e.name==='TypeError';}");
    const char *stress = "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}return 1;}"
                         "('a'+'\\ud800').toWellFormed(churn())==='a\\ufffd';";
    sb_script_options options = sb_script_defaults(); options.memory_bytes = 65536; options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result); limits(); pair_budget(); puts("well-formed UTF-16 strings passed");
}
