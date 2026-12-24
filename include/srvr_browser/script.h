#ifndef SRVR_BROWSER_SCRIPT_H
#define SRVR_BROWSER_SCRIPT_H
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Experimental standalone interpreter. sb_script_run starts with fresh bindings.
 * No DOM, host objects, I/O or browser integration. */
typedef enum {
    SB_SCRIPT_OK, SB_SCRIPT_SYNTAX, SB_SCRIPT_REFERENCE, SB_SCRIPT_TYPE,
    SB_SCRIPT_LIMIT, SB_SCRIPT_CANCELLED, SB_SCRIPT_INVALID,
    SB_SCRIPT_UNCAUGHT, /* Explicit throw with no enclosing handler. */
    SB_SCRIPT_INVALID_CHARACTER, /* DOM token contains ASCII whitespace. */
    SB_SCRIPT_RANGE /* Numeric argument is outside an operation's valid range. */
} sb_script_status;

typedef enum {
    SB_SCRIPT_UNDEFINED, SB_SCRIPT_NULL, SB_SCRIPT_BOOLEAN, SB_SCRIPT_NUMBER,
    SB_SCRIPT_STRING,
    /* Opaque completions. No handle escapes the run. */
    SB_SCRIPT_FUNCTION, SB_SCRIPT_OBJECT
} sb_script_kind;

typedef struct {
    size_t source_bytes, tokens, bindings, depth, memory_bytes, steps;
    /* Polled between tokens and steps. Return nonzero to cancel. */
    int (*cancelled)(void *context);
    void *context;
    size_t call_depth; /* Simultaneously active script calls, excluding the script itself. */
} sb_script_options;

typedef struct {
    sb_script_kind kind;
    double number; /* Boolean values use 0 and 1. */
    size_t offset; /* Zero-based source byte on error, length for end of file. */
    const char *message; /* Borrowed static diagnostic. */
    size_t steps, memory_bytes; /* Work consumed and peak live heap bytes. */
    /* Owned UTF-16 code units. May contain NULs and unpaired surrogates.
     * No terminator is promised. An empty string may have a NULL pointer. */
    uint16_t *string;
    size_t string_length;
    /* Zero-based script containing the diagnostic, or the newly evaluated
     * script on successful eval. Offsets are relative to that source. */
    size_t source_index;
} sb_script_result;

/* Limit fields are maxima. Zero is a real limit. Statements and expressions
 * share a parser depth limit capped at 128. A NULL options pointer selects
 * the defaults. Empty input may have a NULL source. A separate result is
 * required. Keep the borrowed source unchanged until return. The poll may
 * inspect the result but must not modify it. */
sb_script_options sb_script_defaults(void);
sb_script_status sb_script_run(const char *source, size_t length,
                               const sb_script_options *options, sb_script_result *result);
/* Create one isolated script environment. Creation copies the source and
 * options, evaluates the script once and returns its completion. On failure
 * *out is NULL. The cancellation context stays borrowed for the realm's
 * lifetime. Use each realm on one thread at a time. */
typedef struct sb_script_realm sb_script_realm;
sb_script_status sb_script_realm_create(const char *source, size_t length,
                                        const sb_script_options *options,
                                        sb_script_realm **out, sb_script_result *result);
/* Compile a separate script and run it in the existing global environment.
 * The creation script has index 0. A failed compilation consumes no index
 * or declarations. Once execution starts, declarations and completed JS
 * writes survive an error. Source, token, declaration and memory limits
 * cover the whole realm, including temporary storage during compilation.
 * Steps reset per entry. DOM hosts must first drain queued microtasks. */
sb_script_status sb_script_realm_eval(sb_script_realm *realm, const char *source,
                                      size_t length, sb_script_result *result);
/* Call the current value of a script-level binding with no arguments.
 * Supply the exact name bytes. A call gets a fresh step budget. Its peak
 * includes retained state. Script variables and ordinary object writes made
 * before an error, limit or cancellation persist. Results follow the same
 * ownership rules as sb_script_run.
 * Calling or destroying a busy realm returns SB_SCRIPT_INVALID. */
sb_script_status sb_script_realm_call(sb_script_realm *realm, const char *name,
                                      size_t length, sb_script_result *result);
/* Accepts NULL. Successful destruction invalidates the realm pointer. */
sb_script_status sb_script_realm_destroy(sb_script_realm *realm);

/* Dispose a string result before reusing its storage. Other results may
 * also be disposed. Clears the result and accepts NULL. */
void sb_script_result_dispose(sb_script_result *result);
const char *sb_script_status_name(sb_script_status status);

#ifdef __cplusplus
}
#endif
#endif
