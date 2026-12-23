#include <srvr_browser/script.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static void print_result(const sb_script_result *result) {
    switch (result->kind) {
    case SB_SCRIPT_UNDEFINED: puts("undefined"); break;
    case SB_SCRIPT_NULL: puts("null"); break;
    case SB_SCRIPT_BOOLEAN: puts(result->number ? "true" : "false"); break;
    case SB_SCRIPT_FUNCTION: puts("function"); break;
    case SB_SCRIPT_OBJECT: puts("object"); break;
    case SB_SCRIPT_STRING:
        fputs("string: \"", stdout);
        for (size_t i = 0; i < result->string_length; ++i) {
            unsigned unit = result->string[i];
            if (unit == '\\' || unit == '\"') {
                putchar('\\');
                putchar((int)unit);
            } else if (unit < 0x20 || unit > 0x7e) {
                printf("\\u%04x", unit);
            } else {
                putchar((int)unit);
            }
        }
        puts("\"");
        break;
    case SB_SCRIPT_NUMBER:
        if (isnan(result->number)) puts("number: NaN");
        else if (isinf(result->number)) puts(signbit(result->number) ? "number: -Infinity" : "number: Infinity");
        else if (result->number == 0 && signbit(result->number)) puts("number: -0");
        else printf("number: %.17g\n", result->number);
        break;
    }
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fputs("usage: sb-script FILE\n", stderr);
        return 2;
    }
    sb_script_options options = sb_script_defaults();
    if (options.source_bytes == SIZE_MAX) {
        fputs("LimitError at byte 0: invalid source limit\n", stderr);
        return 1;
    }
    FILE *file = fopen(argv[1], "rb");
    if (!file) {
        fputs("InputError at byte 0: cannot open source\n", stderr);
        return 1;
    }
    char *source = malloc(options.source_bytes + 1);
    if (!source) {
        fclose(file);
        fputs("LimitError at byte 0: cannot allocate source buffer\n", stderr);
        return 1;
    }
    size_t length = fread(source, 1, options.source_bytes + 1, file);
    int failed = ferror(file);
    if (fclose(file)) failed = 1;
    if (failed || length > options.source_bytes) {
        if (failed) fprintf(stderr, "InputError at byte %zu: cannot read source\n", length);
        else fprintf(stderr, "LimitError at byte %zu: source limit exceeded\n", options.source_bytes);
        free(source);
        return 1;
    }
    sb_script_result result = {0};
    sb_script_status status = sb_script_run(source, length, &options, &result);
    free(source);
    if (status != SB_SCRIPT_OK) {
        fprintf(stderr, "%s at byte %zu: %s\n", sb_script_status_name(status), result.offset,
                result.message ? result.message : "evaluation failed");
        sb_script_result_dispose(&result);
        return 1;
    }
    print_result(&result);
    sb_script_result_dispose(&result);
    return 0;
}
