#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void number(const char *source, double expected) {
    sb_script_result result;
    assert(sb_script_run(source, strlen(source), NULL, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == expected);
    sb_script_result_dispose(&result);
}
static void boolean(const char *source, int expected) {
    sb_script_result result;
    assert(sb_script_run(source, strlen(source), NULL, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == expected);
    sb_script_result_dispose(&result);
}
static void status(const char *source, sb_script_status expected) {
    sb_script_result result;
    assert(sb_script_run(source, strlen(source), NULL, &result) == expected);
    sb_script_result_dispose(&result);
}

int main(void) {
    number("let f=function(x){return x+1;}; f(4);", 5);
    number("(function(x){return x*2;})(6);", 12);
    number("function apply(f,x){return f(x);} apply(function(v){return v+3;},4);", 7);
    number("let x={f:function(n){return n*2;}}; x.f(5);", 10);
    number("let f=true ? function(){return 8;} : function(){return 9;}; f();", 8);
    number("let f=false ? function(){return 8;} : function(){return 9;}; f();", 9);
    number("let n=5; let f=function(x){let y=x+n; return y;}; n=7; f(3);", 10);
    number("let f=function(x){return x+1;}; let g=f; g(5);", 6);
    boolean("let f=function(){}; let alias=f; f===alias;", 1);
    boolean("let a=function(){}; let b=function(){}; a===b;", 0);
    boolean("let i=0; let a; let b; function save(f){if(i===0) a=f; else b=f; i=i+1;}"
            "while(i<2) save(function(){return 1;}); a!==b;", 1);
    number("let f=function(n){if(n===0) return 0; return n+f(n-1);}; 10+f(5);", 25);
    number("let n=0; false && (n=(function(){return 3;})()); true || (n=4); n;", 0);
    number("let f=function(){return 7;}; 2*(3+f());", 20);
    const char *bad[] = {
        "let f=function named(){};", "function(){};", "{let f=function(){};}",
        "function outer(){let f=function(){};}",
        "while(true) (function(){break;});", "while(true) (function(){continue;});",
        "let f=function(x,x){return x;};", "let f=function(x){let x=1;};"
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) status(bad[i], SB_SCRIPT_SYNTAX);
    sb_script_options opts = sb_script_defaults();
    sb_script_result result;
    const char recursive[] = "let f=function(n){if(n===0) return 1; return f(n-1);}; f(2);";
    opts.call_depth = 3;
    assert(sb_script_run(recursive, strlen(recursive), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 1);
    sb_script_result_dispose(&result);
    opts.call_depth = 2;
    assert(sb_script_run(recursive, strlen(recursive), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    number("(function(){return 42;})();", 42);

    const char first[] = "let offset=4; let f=function(x){return x+offset;};";
    sb_script_realm *realm = NULL;
    assert(sb_script_realm_create(first, strlen(first), NULL, &realm, &result) == SB_SCRIPT_OK && realm);
    sb_script_result_dispose(&result);
    const char second[] = "let old=f; offset=7; f=function(x){return x*2;}; old(3)+f(3);";
    assert(sb_script_realm_eval(realm, second, strlen(second), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 16);
    sb_script_result_dispose(&result);
    const char conflict[] = "offset=99; let old=function(){};";
    assert(sb_script_realm_eval(realm, conflict, strlen(conflict), &result) == SB_SCRIPT_SYNTAX);
    sb_script_result_dispose(&result);
    const char final[] = "offset+old(1)+f(1);";
    assert(sb_script_realm_eval(realm, final, strlen(final), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 17);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    puts("script function expression tests passed");
    return 0;
}
