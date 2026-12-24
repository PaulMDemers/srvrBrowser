#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Evaluate the 20 original condition expressions in two pinned Test262
 * fixtures. Their throw/new harness and the rest of Test262 are not run. */
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/test262/test/language/literals/numeric */
    const char *names[] = {"S7.8.3_A2.1_T1.js", "S7.8.3_A3.1_T1.js"};
    for (size_t f = 0; f < 2; ++f) {
        char path[2048], source[8192];
        int n = snprintf(path, sizeof path, "%s/%s", argv[1], names[f]);
        assert(n > 0 && (size_t)n < sizeof path);
        FILE *file = fopen(path, "rb"); assert(file);
        size_t length = fread(source, 1, sizeof source - 1, file);
        assert(feof(file) && !ferror(file)); fclose(file); source[length] = 0;
        const char *next = source;
        for (int i = 0; i < 10; ++i) {
            char original[80];
            n = f == 0 ? snprintf(original, sizeof original, "if (.%d !== 0.%d)", i, i) :
                         snprintf(original, sizeof original, "if (%d. !== %d)", i, i);
            assert(n > 0 && (size_t)n < sizeof original);
            const char *match = strstr(next, original);
            assert(match && !strstr(match + strlen(original), original));
            const char *expression = match + 4;
            size_t expression_length = (size_t)n - 5;
            char script[80]; assert(expression_length + 2 < sizeof script);
            memcpy(script, expression, expression_length); script[expression_length] = ';';
            script[expression_length + 1] = 0;
            sb_script_result result;
            assert(sb_script_run(script, expression_length + 1, NULL, &result) == SB_SCRIPT_OK);
            assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 0);
            sb_script_result_dispose(&result);
            next = match + n;
        }
        assert(!strstr(next, "if ("));
    }
    puts("Test262 decimal literal subset: 20 condition expressions");
    return 0;
}
