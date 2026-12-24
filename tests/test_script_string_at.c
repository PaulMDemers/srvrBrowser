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

static void cleanup(void) {
    char source[2400];
    size_t used = (size_t)snprintf(source, sizeof source, "let s='");
    memset(source + used, 'x', 1000);
    used += 1000;
    int n = snprintf(source + used, sizeof source - used,
                     "';function spin(){while(true){}}function work(){return (s+s).at(spin());}"
                     "function intact(){return s.length===1000;}");
    assert(n > 0 && (size_t)n < sizeof source - used);
    used += (size_t)n;
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 150;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_realm_create(source, used, &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int i = 0; i < 40; ++i) {
        assert(sb_script_realm_call(realm, "work", 4, &result) == SB_SCRIPT_LIMIT);
        assert(result.message && strstr(result.message, "step limit exceeded"));
        sb_script_result_dispose(&result);
    }
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN &&
           result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

int main(void) {
    check("let s='abc';s.at()==='a' && s.at(1)==='b' && s.at(-1)==='c' && s.at(-3)==='a';");
    check("let s='abc';s.at(3)===undefined && s.at(-4)===undefined && s.at(Infinity)===undefined && "
          "s.at(-Infinity)===undefined;");
    check("let s='abc';s.at(3/2)==='b' && s.at(-3/2)==='c' && s.at(NaN)==='a' && s['at']('1')==='b';");
    check("let s='🌙';s.length===2 && s.at(0)==='\\ud83c' && s.at(-1)==='\\udf19' && s.codePointAt(0)===127769 && "
          "s.codePointAt(1)===57113;");
    check("let s='\\ud800x\\udc00';s.codePointAt(0)===55296 && s.codePointAt(1)===120 && s.codePointAt(2)===56320;");
    check("let s='ab';s.codePointAt()===97 && s.codePointAt(-1)===undefined && s.codePointAt(2)===undefined && "
          "s['codePointAt'](true)===98;");
    check("'a'.at==='b'.at && 'a'.codePointAt==='b'.codePointAt && 'a'.at!=='a'.codePointAt;");
    check("let s='ab';s.at(true)==='b' && s.at(null)==='a' && s.codePointAt(undefined)===97 && "
          "s.codePointAt(Infinity)===undefined;");
    check("let f='abc'.at;try{f(0);}catch(e){e.name==='TypeError';}");
    check("let f='abc'.codePointAt;try{f(0);}catch(e){e.name==='TypeError';}");
    check("let s='x';try{s.at({});}catch(e){e.name==='TypeError';}");
    const char *stress =
        "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}return 1;}"
        "let c=('A'+'🌙').at(churn());let p=('A'+'🌙').codePointAt(churn());c==='\\ud83c' && p===127769;";
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 65536;
    options.steps = 1000000;
    sb_script_result result = {0};
    assert(sb_script_run(stress, strlen(stress), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    const char *unsupported = "'abc'[0];";
    assert(sb_script_run(unsupported, strlen(unsupported), NULL, &result) == SB_SCRIPT_TYPE);
    sb_script_result_dispose(&result);
    cleanup();
    puts("string at and codePointAt passed");
    return 0;
}
