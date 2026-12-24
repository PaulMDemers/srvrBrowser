#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check(const char *source, sb_script_status expected) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_run(source, strlen(source), NULL, &result);
    if (status != expected || (status == SB_SCRIPT_OK &&
        (result.kind != SB_SCRIPT_BOOLEAN || result.number != 1)))
        fprintf(stderr, "%s: %s (%s)\n", source, sb_script_status_name(status), result.message);
    assert(status == expected);
    if (status == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
typedef struct { int armed; unsigned polls; } cancellation;
static int cancel_poll(void *context) {
    cancellation *state = context;
    return state->armed && ++state->polls >= 50;
}
int main(void) {
    check("let o={};o.with=1;o.default=2;o.if=3;o.for=4;o.true=5;o.null=6;o.return=7;"
          "o.with+o.default+o.if+o.for+o.true+o.null+o.return===28 && o['with']===1;", SB_SCRIPT_OK);
    check("let o={};o.else=1;o.class=2;o.new=3;o.while=4;o.typeof=5;o.void=6;"
          "o.else+o.class+o.new+o.while+o.typeof+o.void===21;", SB_SCRIPT_OK);
    const char *bad[] = {"let with=1;", "with({}){}", "with;", "function with(){}", "let class=1;",
                         "let o={with:1};", "let o={if:1};", "let o={};o.__proto__;"};
    for (size_t i = 0; i < sizeof bad/sizeof bad[0]; ++i) check(bad[i], SB_SCRIPT_SYNTAX);
    const char script[] = "let o={};o.with=1;function work(){while(true){o.with=o.with+1;}}"
                          "function intact(){return o.with>0;}";
    sb_script_options options = sb_script_defaults(); options.steps = 120;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT); sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    cancellation state = {0}; options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    assert(sb_script_realm_create(script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); state.armed = 1;
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_CANCELLED); sb_script_result_dispose(&result);
    state.armed = 0;
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result); assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    puts("dot IdentifierName passed");
}
