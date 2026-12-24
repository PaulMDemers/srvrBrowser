#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void check(const char *source) {
    sb_script_result r = {0};
    sb_script_status s = sb_script_run(source, strlen(source), NULL, &r);
    if (s != SB_SCRIPT_OK || r.kind != SB_SCRIPT_BOOLEAN || r.number != 1)
        fprintf(stderr, "%s: %s (%s)\n", source, sb_script_status_name(s), r.message);
    assert(s == SB_SCRIPT_OK && r.kind == SB_SCRIPT_BOOLEAN && r.number == 1);
    sb_script_result_dispose(&r);
}
static void status(const char *source, sb_script_status expected) {
    sb_script_result r = {0};
    sb_script_status s = sb_script_run(source, strlen(source), NULL, &r);
    if (s != expected)
        fprintf(stderr, "%s: %s (%s)\n", source, sb_script_status_name(s), r.message);
    assert(s == expected);
    sb_script_result_dispose(&r);
}
typedef struct {
    int armed;
    unsigned polls;
} cancellation;
static int cancel_poll(void *context) {
    cancellation *c = context;
    return c->armed && ++c->polls >= 60;
}
static void relocation(void) {
    const char source[] = "function run(){let n=0;for(const x of [1,2]){n+=x;}return n===3;}";
    sb_script_realm *r = NULL;
    sb_script_result out = {0};
    assert(sb_script_realm_create(source, strlen(source), NULL, &r, &out) == SB_SCRIPT_OK);
    sb_script_result_dispose(&out);
    const char extra[] = "let other=3;for(let y of [1,2]){other+=y;}";
    assert(sb_script_realm_eval(r, extra, strlen(extra), &out) == SB_SCRIPT_OK);
    sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r, "run", 3, &out) == SB_SCRIPT_OK && out.kind == SB_SCRIPT_BOOLEAN && out.number == 1);
    sb_script_result_dispose(&out);
    const char check_extra[] = "other===6;";
    assert(sb_script_realm_eval(r, check_extra, strlen(check_extra), &out) == SB_SCRIPT_OK &&
           out.kind == SB_SCRIPT_BOOLEAN && out.number == 1);
    sb_script_result_dispose(&out);
    assert(sb_script_realm_destroy(r) == SB_SCRIPT_OK);
}
static void abnormal_cleanup(void) {
    const char initial[] = "let keep=1;";
    const char failing[] = "for(let x of Array.from(Array(100))){throw 1;}";
    sb_script_options o = sb_script_defaults();
    o.memory_bytes = 65536;
    o.steps = 1000000;
    sb_script_realm *r = NULL;
    sb_script_result out = {0};
    assert(sb_script_realm_create(initial, strlen(initial), &o, &r, &out) == SB_SCRIPT_OK);
    sb_script_result_dispose(&out);
    for (int i = 0; i < 8; ++i) {
        sb_script_status s = sb_script_realm_eval(r, failing, strlen(failing), &out);
        if (s != SB_SCRIPT_UNCAUGHT)
            fprintf(stderr, "failed loop %d: %s (%s)\n", i, sb_script_status_name(s), out.message);
        assert(s == SB_SCRIPT_UNCAUGHT);
        sb_script_result_dispose(&out);
    }
    const char verify[] = "keep===1;";
    assert(sb_script_realm_eval(r, verify, strlen(verify), &out) == SB_SCRIPT_OK && out.kind == SB_SCRIPT_BOOLEAN &&
           out.number == 1);
    sb_script_result_dispose(&out);
    assert(sb_script_realm_destroy(r) == SB_SCRIPT_OK);
}
static void limits(void) {
    const char source[] = "let a=Array(4294967295);function work(){for(const x of a){}return true;}function "
                          "intact(){return a.length===4294967295;}";
    sb_script_options o = sb_script_defaults();
    o.steps = 150;
    sb_script_realm *r = NULL;
    sb_script_result out = {0};
    assert(sb_script_realm_create(source, strlen(source), &o, &r, &out) == SB_SCRIPT_OK);
    sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r, "work", 4, &out) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r, "intact", 6, &out) == SB_SCRIPT_OK && out.kind == SB_SCRIPT_BOOLEAN &&
           out.number == 1);
    sb_script_result_dispose(&out);
    assert(sb_script_realm_destroy(r) == SB_SCRIPT_OK);
    cancellation c = {0};
    o = sb_script_defaults();
    o.cancelled = cancel_poll;
    o.context = &c;
    r = NULL;
    assert(sb_script_realm_create(source, strlen(source), &o, &r, &out) == SB_SCRIPT_OK);
    sb_script_result_dispose(&out);
    c.armed = 1;
    assert(sb_script_realm_call(r, "work", 4, &out) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&out);
    c.armed = 0;
    assert(sb_script_realm_call(r, "intact", 6, &out) == SB_SCRIPT_OK && out.kind == SB_SCRIPT_BOOLEAN &&
           out.number == 1);
    sb_script_result_dispose(&out);
    assert(sb_script_realm_destroy(r) == SB_SCRIPT_OK);
}
int main(void) {
    check("let n=0;for(let x of [1,2,3]){n+=x;}n===6;");
    check("let n=0;for(const x of [1,2,3]){n+=x;}n===6;");
    check("let n=0;for(let x of [,undefined,7]){if(x===undefined)n++;else n+=x;}n===9;");
    check("let n=0;for(const x of [1,2,3,4]){if(x===2)continue;if(x===4)break;n+=x;}n===4;");
    check("let n=0;for(let x of [1,2]){for(const y of [3,4]){if(y===3)continue;n+=x*y;}}n===12;");
    check("let a=[1];let n=0;for(let x of a){n+=x;if(x===1)a.push(2);}n===3;");
    check("let n=0;function once(){n++;return [3,4];}let s=0;for(const x of once()){s+=x;}n===1 && s===7;");
    check("let x=9;for(let x of [1,2]){}x===9;");
    check("let n=0;for(let x of [1,2]){x*=2;n+=x;}n===6;");
    check("let a=[1,2,3];let n=0;for(let x of a){n+=x;a.length=0;}n===1;");
    check("let n=0;for(let x of [1,2]){try{if(x===1)continue;n=x;}catch(e){n=9;}}n===2;");
    check("function find(){for(let x of [1,2]){if(x===2)return x;}return 0;}find()===2;");
    check("let o={v:4};let a=[o];let b;for(const x of a){b=x;}b===o;");
    check("let n=0;try{for(const x of [1]){x=2;}}catch(e){n=1;}n===1;");
    status("let x=[1];for(let x of x){}", SB_SCRIPT_REFERENCE);
    status("for(let x of 4){}", SB_SCRIPT_TYPE);
    status("for(let x of [1]){}x;", SB_SCRIPT_REFERENCE);
    status("for(let x of [1],2){}", SB_SCRIPT_SYNTAX);
    status("for(let [x] of [1]){}", SB_SCRIPT_SYNTAX);
    const char *stress = "let s=0;let i=0;while(i<400){for(const x of [{v:i}]){s+=x.v;}i++;}s===79800;";
    sb_script_options o = sb_script_defaults();
    o.memory_bytes = 65536;
    sb_script_result r = {0};
    assert(sb_script_run(stress, strlen(stress), &o, &r) == SB_SCRIPT_OK && r.kind == SB_SCRIPT_BOOLEAN &&
           r.number == 1);
    sb_script_result_dispose(&r);
    const char *root = "function churn(){let i=0;while(i<400){let a=[i,{v:i}];i++;}}let n=0;for(const x of "
                       "[{v:7},{v:9}]){churn();n+=x.v;}n===16;";
    assert(sb_script_run(root, strlen(root), &o, &r) == SB_SCRIPT_OK && r.kind == SB_SCRIPT_BOOLEAN && r.number == 1);
    sb_script_result_dispose(&r);
    relocation();
    abnormal_cleanup();
    limits();
    puts("array for-of passed");
    return 0;
}
