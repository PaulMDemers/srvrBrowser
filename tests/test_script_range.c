#include "script/program.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

_Static_assert(SB_SCRIPT_INVALID_CHARACTER == 8 && SB_SCRIPT_RANGE == 9,
               "new statuses must not renumber existing public results");

/* A synthetic host exception tests dispatch independently of any particular
 * intrinsic that may later produce RangeError. */
static bool global(program *p, const instruction *key, bool write, js_value *value, bool *found) {
    (void)write; (void)value;
    if (!js_matches(p, key->offset, key->name.length, "range")) return true;
    *found = true;
    return js_raise(&p->s, SB_SCRIPT_RANGE, key->offset, "out of range");
}
static bool attach(program *p, void *owner) { p->host.context = owner; return true; }
static void detach(void *context) { (void)context; }
static bool valid(const void *context) { (void)context; return true; }
static void running(program *p, bool active) { (void)p; (void)active; }
int main(void) {
    assert(!strcmp(sb_script_status_name(SB_SCRIPT_RANGE), "RangeError"));
    const char script[] = "function caught(){try{range;}catch(e){return e.name==='RangeError' && e.message==='out of range';}return false;}"
                          "function uncaught(){return range;}function intact(){return true;}";
    js_host host = {.global = global, .attach = attach, .detach = detach, .valid = valid, .running = running};
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(js_realm_create(script, strlen(script), NULL, &host, NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "caught", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "uncaught", 8, &result) == SB_SCRIPT_RANGE &&
           !strcmp(result.message, "out of range"));
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "intact", 6, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    puts("RangeError dispatch passed");
}
