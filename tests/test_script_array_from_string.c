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

static void limit_case(size_t memory, size_t steps, const char *message) {
    char source[4000];
    size_t used = (size_t)snprintf(source, sizeof source, "let s='");
    memset(source + used, 'a', 1500);
    used += 1500;
    int n = snprintf(source + used, sizeof source - used,
                     "';function work(){return Array.from(s);}function intact(){return s.length===1500;}");
    assert(n > 0 && (size_t)n < sizeof source - used);
    used += (size_t)n;
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = memory;
    options.steps = steps;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(source, used, &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
    assert(result.message && strstr(result.message, message));
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    check("let a=Array.from('A🌙B');Array.isArray(a) && a.length===3 && a[0]==='A' && a[1]==='🌙' && a[1].length===2 && a[2]==='B';");
    check("let a=Array.from('\\ud800x\\udc00\\ud83c\\udf19');a.length===4 && a[0]==='\\ud800' && a[1]==='x' && a[2]==='\\udc00' && a[3]==='🌙';");
    check("let a=Array.from('a\\0b');a.length===3 && a[1]==='\\0';");
    check("let a=Array.from('e\\u0301',undefined);a.length===2 && a[0]==='e' && a[1]==='\\u0301';");
    check("let a=Array.from('');a.length===0 && Array.isArray(a);");
    check("let f=Array.from;let a=f('ok');a.length===2 && a[1]==='k';");
    check("let a=Array.from([,undefined,7]);a.length===3 && a.indexOf(undefined)===0 && a[2]===7;");
    check("function map(x){return x;}try{Array.from('x',map);}catch(e){e.name==='TypeError';}");
    const char *stress = "function make(){return 'A'+'🌙'+'B';}let i=0;let a;"
        "while(i<400){a=Array.from(make());i++;}a[1]==='🌙';";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    limit_case(262144, 150, "step limit exceeded");
    limit_case(32768, 1000000, "memory limit exceeded");
    puts("Array.from strings passed");
    return 0;
}
