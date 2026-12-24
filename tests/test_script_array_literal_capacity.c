#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { unsigned polls, stop; sb_script_result *result; int on_step; } cancellation;
static int cancel_poll(void *context) {
    cancellation *state = context;
    if (state->on_step) return state->result->steps != 0;
    return state->stop && ++state->polls >= state->stop;
}
static void limits(void) {
    const char source[] = "[1,[2]];";
    sb_script_result result = {0};
    assert(sb_script_run(source, strlen(source), NULL, &result) == SB_SCRIPT_OK);
    size_t peak = result.memory_bytes, steps = result.steps;
    sb_script_result_dispose(&result);
    sb_script_options options = sb_script_defaults();
    options.source_bytes = strlen(source); options.tokens = 8;
    options.memory_bytes = peak; options.steps = steps;
    assert(sb_script_run(source, strlen(source), &options, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    options.tokens = 7;
    assert(sb_script_run(source, strlen(source), &options, &result) == SB_SCRIPT_LIMIT);
    assert(strstr(result.message, "token limit")); sb_script_result_dispose(&result);
    options.tokens = 8; options.memory_bytes = peak - 1;
    assert(sb_script_run(source, strlen(source), &options, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    options.memory_bytes = peak; options.steps = steps - 1;
    assert(sb_script_run(source, strlen(source), &options, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    /* This expression has no runtime step before its first buffer growth. */
    options = sb_script_defaults(); options.steps = 0;
    assert(sb_script_run(source, strlen(source), &options, &result) == SB_SCRIPT_LIMIT);
    assert(strstr(result.message, "step limit exceeded")); sb_script_result_dispose(&result);
    options = sb_script_defaults(); options.depth = 1;
    assert(sb_script_run(source, strlen(source), &options, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    cancellation state = {.stop = 5}; options = sb_script_defaults();
    options.cancelled = cancel_poll; options.context = &state;
    assert(sb_script_run(source, strlen(source), &options, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result);
    state = (cancellation){.result = &result, .on_step = 1};
    options = sb_script_defaults(); options.cancelled = cancel_poll; options.context = &state;
    assert(sb_script_run(source, strlen(source), &options, &result) == SB_SCRIPT_CANCELLED);
    assert(result.steps == 1); sb_script_result_dispose(&result);
}
static void cases(void) {
    const char *sources[] = {
        "[1,[2]];", "[[[[]]]];", "[[1],[2],[3]];", "[,,[1,,[2]],,];",
        "({a:[1,[2]]});", "[[1,2],[3,4]][1][0]===3;",
        "function f(){return [1,[2]];}f()[1][0]===2;",
        "let a=0;while(a<2){let x=[1,[2]];a=a+x[1][0];}a===2;"
    };
    for (size_t i = 0; i < sizeof sources / sizeof sources[0]; ++i) {
        sb_script_result result = {0};
        sb_script_status status = sb_script_run(sources[i], strlen(sources[i]), NULL, &result);
        if (status != SB_SCRIPT_OK) fprintf(stderr, "%s: %s (%s)\n", sources[i], sb_script_status_name(status), result.message);
        assert(status == SB_SCRIPT_OK);
        if (i >= 5) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
        sb_script_result_dispose(&result);
    }
    char nested[400]; size_t n = 0;
    for (size_t i = 0; i < 40; ++i) nested[n++] = '[';
    nested[n++] = '1';
    for (size_t i = 0; i < 40; ++i) nested[n++] = ']';
    nested[n++] = ';'; nested[n] = 0;
    sb_script_result result = {0};
    assert(sb_script_run(nested, n, NULL, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    char branch[220];
    n = (size_t)snprintf(branch, sizeof branch, "let n=0;while(n<2){if(true){let a=");
    for (size_t i = 0; i < 40; ++i) branch[n++] = '[';
    branch[n++] = '1';
    for (size_t i = 0; i < 40; ++i) branch[n++] = ']';
    int tail = snprintf(branch + n, sizeof branch - n, ";n++;}}n===2;");
    assert(tail > 0 && (size_t)tail < sizeof branch - n);
    n += (size_t)tail;
    assert(sb_script_run(branch, n, NULL, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    n = 0; for (size_t i = 0; i < 129; ++i) nested[n++] = '[';
    nested[n++] = '1'; for (size_t i = 0; i < 129; ++i) nested[n++] = ']';
    nested[n++] = ';'; nested[n] = 0;
    assert(sb_script_run(nested, n, NULL, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
}
static void realm_eval(void) {
    const char first[] = "let keep='seven';function stable(){return keep==='seven';}";
    const char second[] = "[[[[[[[[1]]]]]]]];";
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(first, strlen(first), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_eval(realm, second, strlen(second), &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "stable", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}
static void failed_eval(void) {
    const char first[] = "let keep='seven';function stable(){return keep==='seven';}";
    char second[120]; size_t n = 0;
    for (size_t i = 0; i < 40; ++i) second[n++] = '[';
    memcpy(second + n, "'value'", 7); n += 7;
    for (size_t i = 0; i < 40; ++i) second[n++] = ']';
    second[n++] = ';'; second[n] = 0;
    unsigned found = 0;
    for (size_t cap = 4096; cap <= 131072 && !found; cap += 512) {
        sb_script_options options = sb_script_defaults(); options.memory_bytes = cap;
        sb_script_realm *realm = NULL; sb_script_result result = {0};
        sb_script_status status = sb_script_realm_create(first, strlen(first), &options, &realm, &result);
        sb_script_result_dispose(&result);
        if (status != SB_SCRIPT_OK) continue;
        status = sb_script_realm_eval(realm, second, n, &result);
        if (status == SB_SCRIPT_LIMIT && result.offset > 0 &&
            strstr(result.message, "memory limit exceeded")) {
            sb_script_result_dispose(&result);
            assert(sb_script_realm_call(realm, "stable", 6, &result) == SB_SCRIPT_OK && result.number == 1);
            sb_script_result_dispose(&result);
            found = 1;
        } else sb_script_result_dispose(&result);
        assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    }
    assert(found);
    cancellation state = {0}; sb_script_options options = sb_script_defaults();
    options.cancelled = cancel_poll; options.context = &state;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_realm_create(first, strlen(first), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); state.stop = 30;
    assert(sb_script_realm_eval(realm, second, n, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result); state.stop = 0;
    assert(sb_script_realm_call(realm, "stable", 6, &result) == SB_SCRIPT_OK && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_eval(realm, second, n, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}
int main(void) { cases(); limits(); realm_eval(); failed_eval(); puts("array literal capacity passed"); }
