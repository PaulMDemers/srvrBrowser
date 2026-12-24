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

static void budget(const char *method, int copy) {
    char source[5000];
    size_t used = (size_t)snprintf(source, sizeof source, copy ? "let s=' " : "let s='");
    memset(source + used, copy ? 'a' : ' ', 4000);
    used += 4000;
    int n = snprintf(source + used, sizeof source - used,
                     "%s';function work(){while(true){let x=s.%s();}}function intact(){return s.length===%d;}",
                     copy ? " " : "", method, copy ? 4002 : 4000);
    assert(n > 0 && (size_t)n < sizeof source - used);
    used += (size_t)n;
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 180;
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
    check("let s='  x  ';s.trim()==='x' && s.trimStart()==='x  ' && s.trimEnd()==='  x';");
    check("let s='\\t\\n\\v\\f\\r \\u00a0\\u1680\\u2000\\u2001\\u2002\\u2003\\u2004\\u2005\\u2006\\u2007\\u2008\\u2009\\u200a\\u2028\\u2029\\u202f\\u205f\\u3000\\ufeff';"
          "s.trim()==='' && (s+'x'+s).trim()==='x' && (s+'x'+s).trimStart()==='x'+s && (s+'x'+s).trimEnd()===s+'x';");
    check("let s='\\u0085\\u180e\\u200b\\u200c';s.trim()===s && (' '+s+' ').trim()===s;");
    check("let s=' \\ud800x\\udc00 ';s.trim()==='\\ud800x\\udc00' && ''.trim()==='' && '   '.trim()==='';");
    check("let s=' x ';s['trim']()==='x' && s['trimStart']()==='x ' && s['trimEnd']()===' x' && "
          "s.trimLeft===s.trimStart && s.trimRight===s.trimEnd && s.trimLeft()==='x ' && s.trimRight()===' x';");
    check("let s=' x ';s.trim({})==='x' && 'x'.trim==='y'.trim && 'x'.trim!=='x'.trimEnd;");
    check("let f=' x '.trim;try{f();}catch(e){e.name==='TypeError';}");
    const char *stress =
        "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}return 1;}"
        "(' '+'🌙'+' ').trim(churn())==='🌙' && ('a'+'b').trim(churn())==='ab';";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    budget("trim", 0);
    budget("trimStart", 0);
    budget("trimEnd", 0);
    budget("trim", 1);
    puts("string trim passed");
    return 0;
}
