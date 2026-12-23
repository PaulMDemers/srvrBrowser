#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    sb_script_realm *self, *other;
    int reenter, cancelled, attempted, other_ok;
    size_t cancel_after;
    sb_script_result *active;
} poll_state;

static int poll(void *context) {
    poll_state *state = context;
    if (state->reenter && state->self && !state->attempted) {
        state->attempted = 1;
        sb_script_result nested;
        if (state->active) {
            sb_script_result before = *state->active;
            assert(sb_script_realm_call(state->self, "read", 4, state->active) == SB_SCRIPT_INVALID);
            assert(state->active->kind == before.kind && state->active->steps == before.steps &&
                   state->active->string == before.string && state->active->offset == before.offset);
        }
        assert(sb_script_realm_call(state->self, "read", 4, &nested) == SB_SCRIPT_INVALID);
        sb_script_result_dispose(&nested);
        assert(sb_script_realm_destroy(state->self) == SB_SCRIPT_INVALID);
        assert(sb_script_realm_call(state->other, "read", 4, &nested) == SB_SCRIPT_OK &&
               nested.kind == SB_SCRIPT_NUMBER && nested.number == 90);
        sb_script_result_dispose(&nested);
        state->other_ok = 1;
    }
    return state->cancelled || (state->cancel_after && state->active &&
                                state->active->steps >= state->cancel_after);
}

static void call_number(sb_script_realm *realm, const char *name, double expected) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == expected);
    sb_script_result_dispose(&result);
}

static void call_status(sb_script_realm *realm, const char *name, sb_script_status status) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == status &&
           result.kind == SB_SCRIPT_UNDEFINED && !result.string);
    sb_script_result_dispose(&result);
}

int main(void) {
    char source[] =
        "let count=0; let alias=inc; let root={child:{value:42},text:'ke'+'pt'}; root.self=root;"
        "function inc(){count=count+1; return count;}"
        "function read(){return count;}"
        "function change(){alias=read;}"
        "function arg(x){return x;}"
        "function fail(){count=count+3; missing;}"
        "function bad(){count=count+2; null.x;}"
        "function thrower(){count=count+4; throw 1;}"
        "function spin(){count=count+5; while(true){}}"
        "function pressure(){let i=0; while(i<200){{let a={s:'waste'+i}; a.self=a; i=i+1;}} return root.child.value;}"
        "function text(){return root.self.text;}";
    const char other_source[] = "let count=90; function read(){return count;}";
    sb_script_result result;
    sb_script_realm *realm = NULL, *other = NULL;
    assert(sb_script_realm_create(other_source, strlen(other_source), NULL, &other, &result) == SB_SCRIPT_OK && other);
    sb_script_result_dispose(&result);
    poll_state state = {.other = other};
    sb_script_options opts = sb_script_defaults();
    opts.memory_bytes = 65536;
    opts.steps = 20000;
    opts.cancelled = poll;
    opts.context = &state;
    assert(sb_script_realm_create(source, strlen(source), &opts, &realm, &result) == SB_SCRIPT_OK && realm);
    sb_script_result_dispose(&result);
    state.self = realm;
    opts.steps = 0; opts.memory_bytes = 0; opts.cancelled = NULL;
    memset(source, 'x', sizeof source - 1);
    call_number(realm, "inc", 1);
    call_number(realm, "alias", 2);
    assert(sb_script_realm_call(realm, "arg", 3, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "change", 6, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call_number(realm, "alias", 2);
    const char exact_name[] = {'r','e','a','d'};
    assert(sb_script_realm_call(realm, exact_name, sizeof exact_name, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 2);
    sb_script_result_dispose(&result);
    const char nul_name[] = {'r','e','a','d',0,'x'};
    assert(sb_script_realm_call(realm, nul_name, sizeof nul_name, &result) == SB_SCRIPT_REFERENCE);
    sb_script_result_dispose(&result);
    call_number(other, "read", 90);
    call_status(realm, "unknown", SB_SCRIPT_REFERENCE);
    call_status(realm, "count", SB_SCRIPT_TYPE);
    call_status(realm, "fail", SB_SCRIPT_REFERENCE);
    call_number(realm, "read", 5);
    call_status(realm, "bad", SB_SCRIPT_TYPE);
    call_number(realm, "read", 7);
    call_status(realm, "thrower", SB_SCRIPT_UNCAUGHT);
    call_number(realm, "read", 11);
    call_status(realm, "spin", SB_SCRIPT_LIMIT);
    call_number(realm, "read", 16);
    state.cancelled = 1;
    call_status(realm, "inc", SB_SCRIPT_CANCELLED);
    state.cancelled = 0;
    call_number(realm, "read", 16);
    state.reenter = 1;
    state.active = &result;
    assert(sb_script_realm_call(realm, "inc", 3, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 17);
    sb_script_result_dispose(&result);
    state.active = NULL;
    assert(state.attempted && state.other_ok);
    state.reenter = 0;
    state.active = &result; state.cancel_after = 1000;
    assert(sb_script_realm_call(realm, "pressure", 8, &result) == SB_SCRIPT_CANCELLED &&
           result.steps >= 1000);
    sb_script_result_dispose(&result);
    state.active = NULL; state.cancel_after = 0;
    for (int i = 0; i < 10; ++i) call_number(realm, "pressure", 42);
    size_t publication_peak = 0;
    for (int i = 0; i < 10; ++i) {
        assert(sb_script_realm_call(realm, "text", 4, &result) == SB_SCRIPT_OK &&
               result.kind == SB_SCRIPT_STRING && result.string_length == 4);
        if (!i) publication_peak = result.memory_bytes;
        else assert(result.memory_bytes == publication_peak);
        sb_script_result_dispose(&result);
    }
    sb_script_result saved;
    assert(sb_script_realm_call(realm, "text", 4, &saved) == SB_SCRIPT_OK &&
           saved.kind == SB_SCRIPT_STRING && saved.string_length == 4 &&
           saved.string[0] == 'k' && saved.string[1] == 'e' &&
           saved.string[2] == 'p' && saved.string[3] == 't');
    assert(sb_script_realm_call(realm, NULL, 0, &result) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "", 0, &result) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(NULL, "read", 4, &result) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "read", 4, NULL) == SB_SCRIPT_INVALID);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    assert(saved.string_length == 4 && saved.string[0] == 'k' && saved.string[3] == 't');
    sb_script_result_dispose(&saved);
    assert(sb_script_realm_destroy(other) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(NULL) == SB_SCRIPT_OK);

    realm = NULL;
    assert(sb_script_realm_create(NULL, 0, NULL, &realm, &result) == SB_SCRIPT_OK && realm);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    realm = NULL;
    const char initial_string[] = "'ready';";
    assert(sb_script_realm_create(initial_string, strlen(initial_string), NULL, &realm, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_STRING && result.string_length == 5);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    assert(result.string[0] == 'r' && result.string[4] == 'y');
    sb_script_result_dispose(&result);
    sb_script_options tiny = sb_script_defaults(); tiny.memory_bytes = 1;
    realm = NULL;
    assert(sb_script_realm_create(initial_string, strlen(initial_string), &tiny, &realm, &result) == SB_SCRIPT_LIMIT && !realm);
    sb_script_result_dispose(&result);
    const char only_function[] = "function f(){return 42;}";
    realm = NULL;
    assert(sb_script_realm_create(only_function, strlen(only_function), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call_number(realm, "f", 42);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    realm = NULL;
    assert(sb_script_realm_create("let x=;", 7, NULL, &realm, &result) == SB_SCRIPT_SYNTAX && !realm);
    sb_script_result_dispose(&result);
    puts("script realm tests passed");
    return 0;
}
