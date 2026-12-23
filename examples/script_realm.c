#include <srvr_browser/script.h>
#include <stdio.h>
#include <string.h>

static int create_realm(const char *source, sb_script_realm **realm) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_create(source, strlen(source), NULL, realm, &result);
    if (status != SB_SCRIPT_OK)
        fprintf(stderr, "%s at byte %zu: %s\n", sb_script_status_name(status), result.offset,
                result.message ? result.message : "realm creation failed");
    sb_script_result_dispose(&result);
    return status == SB_SCRIPT_OK ? 0 : -1;
}

static int record(sb_script_realm *realm, const char *label, double expected) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, "record", 6, &result);
    int failed = status != SB_SCRIPT_OK || result.kind != SB_SCRIPT_NUMBER || result.number != expected;
    if (status != SB_SCRIPT_OK)
        fprintf(stderr, "%s at byte %zu: %s\n", sb_script_status_name(status), result.offset,
                result.message ? result.message : "realm call failed");
    else if (failed)
        fputs("Unexpected realm result\n", stderr);
    else
        printf("%s %.0f\n", label, result.number);
    sb_script_result_dispose(&result);
    return failed ? -1 : 0;
}

int main(void) {
    const char source[] = "let observations={count:0};"
                          "function record(){observations.count=observations.count+1;"
                          "return observations.count;}";
    sb_script_realm *a = NULL, *b = NULL;
    int failed = create_realm(source, &a) || create_realm(source, &b) ||
                 record(a, "A", 1) || record(a, "A", 2) || record(b, "B", 1);
    sb_script_status a_destroyed = sb_script_realm_destroy(a);
    sb_script_status b_destroyed = sb_script_realm_destroy(b);
    if (a_destroyed != SB_SCRIPT_OK || b_destroyed != SB_SCRIPT_OK) {
        fputs("Realm destruction failed\n", stderr);
        failed = 1;
    }
    return failed ? 1 : 0;
}
