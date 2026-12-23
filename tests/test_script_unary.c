#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void boolean(const char *source, int value) {
    sb_script_result result;
    assert(sb_script_run(source, strlen(source), NULL, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == value);
    sb_script_result_dispose(&result);
}
static void number(const char *source, double value) {
    sb_script_result result;
    assert(sb_script_run(source, strlen(source), NULL, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == value);
    sb_script_result_dispose(&result);
}
static void status(const char *source, sb_script_status expected) {
    sb_script_result result;
    assert(sb_script_run(source, strlen(source), NULL, &result) == expected);
    sb_script_result_dispose(&result);
}
static void text(const sb_script_result *result, const char *expected) {
    assert(result->kind == SB_SCRIPT_STRING && result->string_length == strlen(expected));
    for (size_t i = 0; i < result->string_length; ++i)
        assert(result->string[i] == (uint16_t)(unsigned char)expected[i]);
}
static int cancel(void *context) {
    ++*(unsigned *)context;
    return 1;
}

typedef struct { sb_script_result *result; int armed; } interrupt_state;
static int interrupt_work(void *context) {
    interrupt_state *state = context;
    return state->armed && state->result->steps >= 50;
}
static void budgeted_cycles(void) {
    const char source[] =
        "let root={value:42}; root.self=root;"
        "function churn(){let i=0; while(i<300){{let a={text:'cycle'+i};"
        "a.self=a; void a; typeof a; i=i+1;}} return typeof root;}";
    sb_script_result result;
    interrupt_state state = {.result = &result};
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 24576;
    options.cancelled = interrupt_work;
    options.context = &state;
    sb_script_realm *realm = NULL;
    assert(sb_script_realm_create(source, strlen(source), &options, &realm, &result) == SB_SCRIPT_OK && realm);
    sb_script_result_dispose(&result);
    state.armed = 1;
    assert(sb_script_realm_call(realm, "churn", 5, &result) == SB_SCRIPT_CANCELLED &&
           result.kind == SB_SCRIPT_UNDEFINED && !result.string && result.steps >= 50);
    sb_script_result_dispose(&result);
    state.armed = 0;
    for (int i = 0; i < 2; ++i) {
        assert(sb_script_realm_call(realm, "churn", 5, &result) == SB_SCRIPT_OK &&
               result.memory_bytes <= options.memory_bytes);
        text(&result, "object");
        sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    sb_script_result result;
    assert(sb_script_run("typeof 1;", 9, NULL, &result) == SB_SCRIPT_OK);
    text(&result, "number");
    sb_script_result_dispose(&result);
    boolean("typeof undefined === 'undefined';", 1);
    boolean("typeof null === 'object';", 1);
    boolean("typeof true === 'boolean';", 1);
    boolean("typeof 42 === 'number';", 1);
    boolean("typeof NaN === 'number';", 1);
    boolean("typeof Infinity === 'number';", 1);
    boolean("typeof 'text' === 'string';", 1);
    boolean("typeof ({}) === 'object';", 1);
    boolean("function f(){} typeof f === 'function';", 1);
    boolean("typeof missing === 'undefined';", 1);
    boolean("typeof (((missing))) === 'undefined';", 1);
    boolean("let x; typeof x === 'undefined';", 1);
    status("typeof x; let x=1;", SB_SCRIPT_REFERENCE);
    status("{typeof x; let x=1;}", SB_SCRIPT_REFERENCE);
    status("typeof missing();", SB_SCRIPT_REFERENCE);
    status("typeof missing.x;", SB_SCRIPT_REFERENCE);
    status("typeof null.x;", SB_SCRIPT_TYPE);
    status("typeof (1)();", SB_SCRIPT_TYPE);
    status("void missing;", SB_SCRIPT_REFERENCE);
    status("void null.x;", SB_SCRIPT_TYPE);
    status("function f(){throw 7;} void f();", SB_SCRIPT_UNCAUGHT);
    status("function f(){throw 7;} typeof f();", SB_SCRIPT_UNCAUGHT);
    boolean("typeof 1+2 === 'number2';", 1);
    number("void 1 ? 2 : 3;", 3);
    number("let n=0; void (n=n+1); n;", 1);
    number("let n=0; typeof (n=n+1); n;", 1);
    boolean("void 0 === undefined;", 1);
    boolean("typeof void 0 === 'undefined';", 1);
    boolean("void typeof 1 === undefined;", 1);
    boolean("typeof !0 === 'boolean';", 1);
    status("typeof;", SB_SCRIPT_SYNTAX);
    status("void;", SB_SCRIPT_SYNTAX);
    status("typeof (1+);", SB_SCRIPT_SYNTAX);
    char nested[700];
    for (size_t count = 127; count <= 128; ++count) {
        size_t at = 0;
        for (size_t i = 0; i < count; ++i) { memcpy(nested + at, "void ", 5); at += 5; }
        nested[at++] = '1'; nested[at++] = ';'; nested[at] = 0;
        assert(sb_script_run(nested, at, NULL, &result) ==
               (count == 127 ? SB_SCRIPT_OK : SB_SCRIPT_LIMIT));
        if (count == 127) assert(result.kind == SB_SCRIPT_UNDEFINED);
        sb_script_result_dispose(&result);
    }
    sb_script_options options = sb_script_defaults(); options.steps = 0;
    assert(sb_script_run("void 1;", 7, &options, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    unsigned polls = 0;
    options = sb_script_defaults(); options.cancelled = cancel; options.context = &polls;
    assert(sb_script_run("typeof x;", 9, &options, &result) == SB_SCRIPT_CANCELLED && polls);
    sb_script_result_dispose(&result);
    number("void 1 ? 0 : 42;", 42);

    const char first[] = "function read(){return typeof later;}";
    sb_script_realm *realm = NULL;
    assert(sb_script_realm_create(first, strlen(first), NULL, &realm, &result) == SB_SCRIPT_OK && realm);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "read", 4, &result) == SB_SCRIPT_OK);
    text(&result, "undefined");
    sb_script_result_dispose(&result);
    const char second[] = "let later=7;";
    assert(sb_script_realm_eval(realm, second, strlen(second), &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "read", 4, &result) == SB_SCRIPT_OK);
    text(&result, "number");
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    budgeted_cycles();
    puts("script unary tests passed");
    return 0;
}
