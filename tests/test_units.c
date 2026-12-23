#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_script_realm *create(const char *source, const sb_script_options *options) {
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_realm_create(source, strlen(source), options, &realm, &result) == SB_SCRIPT_OK && realm);
    sb_script_result_dispose(&result);
    return realm;
}
static void eval_number(sb_script_realm *realm, const char *source, double number, size_t unit) {
    sb_script_result result;
    assert(sb_script_realm_eval(realm, source, strlen(source), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == number && result.source_index == unit);
    sb_script_result_dispose(&result);
}
static void eval_error(sb_script_realm *realm, const char *source, sb_script_status expected,
                       size_t unit, size_t offset) {
    sb_script_result result;
    assert(sb_script_realm_eval(realm, source, strlen(source), &result) == expected &&
           result.source_index == unit && result.offset == offset && result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
}
static void call_number(sb_script_realm *realm, const char *name, double number) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == number);
    sb_script_result_dispose(&result);
}

typedef struct { sb_script_realm *realm; sb_script_result *active; int armed, invoked; } poll_state;
static int cancel_and_reenter(void *context) {
    poll_state *state = context;
    if (state->armed && !state->invoked) {
        state->invoked = 1;
        sb_script_result before = *state->active;
        assert(sb_script_realm_eval(state->realm, "1;", 2, state->active) == SB_SCRIPT_INVALID);
        assert(state->active->kind == before.kind && state->active->steps == before.steps &&
               state->active->source_index == before.source_index && state->active->string == before.string);
        assert(sb_script_realm_destroy(state->realm) == SB_SCRIPT_INVALID);
        return 1;
    }
    return 0;
}

static void cumulative_limits(void) {
    const char first[] = "let a=1;", second[] = "let b=2;";
    sb_script_options opts = sb_script_defaults();
    sb_script_result result;
    opts.source_bytes = strlen(first) + strlen(second);
    sb_script_realm *realm = create(first, &opts);
    assert(sb_script_realm_eval(realm, second, strlen(second), &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_eval(realm, "1;", 2, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    opts = sb_script_defaults(); opts.tokens = 10;
    realm = create(first, &opts);
    assert(sb_script_realm_eval(realm, second, strlen(second), &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_eval(realm, "1;", 2, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    /* Compound operators consume one token even though they emit extra code,
     * whether introduced in the initial unit or a later one. */
    opts = sb_script_defaults(); opts.tokens = 11;
    realm = create("let a=1; a+=2;", &opts);
    eval_number(realm, "a;", 3, 1);
    assert(sb_script_realm_eval(realm, "1;", 2, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    opts = sb_script_defaults(); opts.tokens = 11;
    realm = create("let a=1;", &opts);
    eval_number(realm, "a+=2;", 3, 1);
    eval_number(realm, "a;", 3, 2);
    assert(sb_script_realm_eval(realm, "1;", 2, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    opts = sb_script_defaults(); opts.bindings = 2;
    realm = create(first, &opts);
    assert(sb_script_realm_eval(realm, second, strlen(second), &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_eval(realm, "let c=3;", 8, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

static void memory_recovery(void) {
    const char *initial = "function read(){return 42;}";
    char addition[4100];
    memcpy(addition, "let value='", 11);
    memset(addition + 11, 'x', 4000);
    memcpy(addition + 4011, "';", 3);
    sb_script_result result;
    sb_script_realm *probe = NULL;
    assert(sb_script_realm_create(initial, strlen(initial), NULL, &probe, &result) == SB_SCRIPT_OK);
    size_t baseline = result.memory_bytes;
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(probe) == SB_SCRIPT_OK);
    size_t tested = 0;
    for (size_t extra = 0; extra <= 1024; extra += 128) {
        sb_script_options opts = sb_script_defaults(); opts.memory_bytes = baseline + extra;
        sb_script_realm *realm = NULL;
        sb_script_status status = sb_script_realm_create(initial, strlen(initial), &opts, &realm, &result);
        sb_script_result_dispose(&result);
        if (status != SB_SCRIPT_OK) continue;
        status = sb_script_realm_call(realm, "read", 4, &result);
        sb_script_result_dispose(&result);
        if (status == SB_SCRIPT_OK) {
            ++tested;
            for (int i = 0; i < 3; ++i) {
                assert(sb_script_realm_eval(realm, addition, strlen(addition), &result) == SB_SCRIPT_LIMIT);
                sb_script_result_dispose(&result);
                call_number(realm, "read", 42);
            }
        }
        assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    }
    assert(tested > 0);
}

int main(void) {
    sb_script_realm *realm = create("function read(){return later();}", NULL);
    sb_script_result result;
    assert(sb_script_realm_call(realm, "read", 4, &result) == SB_SCRIPT_REFERENCE &&
           result.source_index == 0 && result.offset == 23);
    sb_script_result_dispose(&result);
    eval_number(realm, "function later(){return 3;} read();", 3, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    realm = create("let n=1; function read(){return n;}", NULL);
    const char conflict[] = "n=2; let n=3;";
    eval_error(realm, conflict, SB_SCRIPT_SYNTAX, 1, 9);
    call_number(realm, "read", 1);
    eval_error(realm, "n=2; throw 'x';", SB_SCRIPT_UNCAUGHT, 1, 5);
    call_number(realm, "read", 2);
    eval_number(realm, "n;", 2, 2);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    realm = create("function f(){return 3;} let old=f; f='changed';", NULL);
    eval_number(realm, "function f(){return 5;} old()+f();", 8, 1);
    eval_number(realm, "let holder=old; holder();", 3, 2);
    const char lexical_conflict[] = "function holder(){return 7;}";
    eval_error(realm, lexical_conflict, SB_SCRIPT_SYNTAX, 3, 9);
    eval_error(realm, "missing;", SB_SCRIPT_REFERENCE, 3, 0);
    eval_number(realm, "holder();", 3, 4);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    char mutable[] = "let obj={message:'first'}; obj.self=obj; function old(){return obj.message.length;}";
    realm = create(mutable, NULL);
    memset(mutable, 'x', sizeof mutable - 1);
    eval_number(realm, "let saved=obj; obj.extra={word:'second'}; old()+saved.self.extra.word.length;", 11, 1);
    eval_number(realm, "saved.self===obj ? 1 : 0;", 1, 2);
    eval_error(realm, "let broken=;", SB_SCRIPT_SYNTAX, 3, 11);
    eval_error(realm, "missing;", SB_SCRIPT_REFERENCE, 3, 0);
    eval_number(realm, "old();", 5, 4);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    realm = create("function f(){return 3;} f='changed';", NULL);
    eval_error(realm, "function f( {", SB_SCRIPT_SYNTAX, 1, 12);
    eval_number(realm, "f==='changed' ? 1 : 0;", 1, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    realm = create("// previous file has no newline", NULL);
    assert(sb_script_realm_eval(realm, "", 0, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_UNDEFINED && result.source_index == 1);
    sb_script_result_dispose(&result);
    eval_number(realm, "1;", 1, 2);
    eval_error(realm, "let a=", SB_SCRIPT_SYNTAX, 3, 6);
    eval_number(realm, "2;", 2, 3);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    realm = create("", NULL);
    const char unit_one[] = "function first(){throw 1;}";
    const char unit_two[] = "function second(){throw 2;}";
    assert(sb_script_realm_eval(realm, unit_one, strlen(unit_one), &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_eval(realm, unit_two, strlen(unit_two), &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "first", 5, &result) == SB_SCRIPT_UNCAUGHT &&
           result.source_index == 1 && result.offset == 17);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "second", 6, &result) == SB_SCRIPT_UNCAUGHT &&
           result.source_index == 2 && result.offset == 18);
    sb_script_result_dispose(&result);
    eval_number(realm, "try{first();}catch(e){try{second();}catch(x){e+x;}}", 3, 3);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);

    poll_state state = {0};
    sb_script_options opts = sb_script_defaults(); opts.cancelled = cancel_and_reenter; opts.context = &state;
    realm = create("let x=4; function read(){return x;}", &opts);
    state.realm = realm; state.active = &result; state.armed = 1;
    assert(sb_script_realm_eval(realm, "let y=8;", 8, &result) == SB_SCRIPT_CANCELLED && state.invoked);
    sb_script_result_dispose(&result);
    state.armed = 0;
    call_number(realm, "read", 4);
    eval_number(realm, "let y=8; y;", 8, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    cumulative_limits();
    memory_recovery();
    puts("script unit tests passed");
    return 0;
}
