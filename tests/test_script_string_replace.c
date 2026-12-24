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
                     "';function work(){return s.replaceAll('a',\"$`\");}function intact(){return s.length===4000;}");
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


/* The first pass fits this budget; failure occurs while copying the result. */
static void copy_abort(void) {
    char source[5000];
    size_t used = (size_t)snprintf(source, sizeof source, "let s='");
    memset(source + used, 'a', 4000);
    used += 4000;
    int n = snprintf(source + used, sizeof source - used,
                     "';function work(){return s.replace('a','z');}function intact(){return s.length===4000;}");
    assert(n > 0 && (size_t)n < sizeof source - used);
    used += (size_t)n;
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 110;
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

    cancellation state = {.threshold = 100};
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


/* Token scanning must charge progress even when each $& expands to zero units. */
static void odd_substitution_budget(void) {
    char source[5000];
    size_t used = (size_t)snprintf(source, sizeof source, "let r='x");
    for (size_t i = 0; i < 2048; ++i) {
        source[used++] = '$';
        source[used++] = '&';
    }
    int n = snprintf(source + used, sizeof source - used,
                     "';function work(){return ''.replaceAll('',r);}function intact(){return r.length===4097;}");
    assert(n > 0 && (size_t)n < sizeof source - used);
    used += (size_t)n;
    sb_script_options options = sb_script_defaults();
    options.steps = 100;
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
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_STRING && result.string_length == 1 && result.string[0] == 'x');
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    check("'ababa'.replace('a','x')==='xbaba' && 'ababa'.replaceAll('a','x')==='xbxbx';");
    check("let s='abc';s.replace('b',\"$$|$&|$`|$'|$1|$<x>|$\")===\"a$|b|a|c|$1|$<x>|$c\";");
    check("let s='aba';s.replace('a',\"<$`|$'|$&>\")===\"<|ba|a>ba\" && "
          "s.replaceAll('a',\"<$`|$'|$&>\")===\"<|ba|a>b<ab||a>\";");
    check("'ab'.replace('','-')==='-ab' && 'ab'.replaceAll('','-')==='-a-b-' && "
          "''.replaceAll('','x')==='x' && 'aaa'.replaceAll('aa','x')==='xa';");
    check("'🌙'.replaceAll('','-')==='-\\ud83c-\\udf19-' && "
          "'🌙'.replace('\\udf19','x')==='\\ud83cx' && '\\ud800x'.replaceAll('x','')==='\\ud800';");
    check("'x'.replace('q','z')==='x' && 'undefined'.replace() === 'undefined' && "
          "'true'.replace(true,12)==='12' && 'null'.replace(null,false)==='false';");
    check("'a'.replace('',\"$`$'\")==='aa' && 'a'.replaceAll('',\"$`$'\")==='aaa' && "
          "'abc'['replaceAll']('b','$&')==='abc';");
    check("'a'.replace==='b'.replace && 'a'.replace!=='a'.replaceAll;");
    check("let f='abc'.replace;try{f('a','x');}catch(e){e.name==='TypeError';}");
    const char *stress =
        "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}return 'x';}"
        "('a'+'x').replace(churn(),'b')==='ab' && ('a'+'x').replaceAll('x',churn())==='ax';";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    const char *unsupported = "'a'.replace('a',function(){return 'x';});";
    assert(sb_script_run(unsupported, strlen(unsupported), NULL, &result) == SB_SCRIPT_TYPE);
    sb_script_result_dispose(&result);
    budget();
    copy_abort();
    odd_substitution_budget();
    puts("string replace passed");
    return 0;
}
