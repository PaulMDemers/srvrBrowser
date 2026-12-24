#ifndef SB_SCRIPT_INTERNAL_H
#define SB_SCRIPT_INTERNAL_H
#include <srvr_browser/script.h>
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    JS_EOF, JS_NAME, JS_NUMBER, JS_LET, JS_CONST, JS_TRUE, JS_FALSE, JS_NULL,
    JS_SEMI, JS_LPAREN, JS_RPAREN, JS_ASSIGN, JS_PLUS, JS_MINUS, JS_STAR,
    JS_SLASH, JS_PERCENT, JS_BANG, JS_EQ, JS_NE, JS_LT, JS_LE, JS_GT, JS_GE,
    JS_LBRACE, JS_RBRACE, JS_IF, JS_ELSE, JS_WHILE, JS_FOR, JS_DO,
    JS_QUESTION, JS_COLON, JS_AND, JS_OR, JS_COALESCE, JS_BREAK, JS_CONTINUE,
    JS_FUNCTION, JS_RETURN, JS_COMMA, JS_STRING, JS_DOT, JS_TRY, JS_CATCH, JS_THROW,
    JS_TYPEOF, JS_VOID, JS_ADD_ASSIGN, JS_SUB_ASSIGN, JS_MUL_ASSIGN,
    JS_DIV_ASSIGN, JS_REM_ASSIGN, JS_INCREMENT, JS_DECREMENT,
    JS_PRE_INCREMENT, JS_PRE_DECREMENT, JS_AND_ASSIGN, JS_OR_ASSIGN, JS_COALESCE_ASSIGN,
    JS_LBRACKET, JS_RBRACKET, JS_POWER, JS_POWER_ASSIGN, JS_BIT_NOT, JS_BIT_AND, JS_BIT_OR, JS_BIT_XOR,
    JS_LSHIFT, JS_RSHIFT, JS_URSHIFT, JS_BIT_AND_ASSIGN, JS_BIT_OR_ASSIGN,
    JS_BIT_XOR_ASSIGN, JS_LSHIFT_ASSIGN, JS_RSHIFT_ASSIGN, JS_URSHIFT_ASSIGN,
    JS_RESERVED
} js_token_kind;

static inline js_token_kind js_logical_assignment(js_token_kind kind) {
    switch (kind) {
        case JS_AND_ASSIGN: return JS_AND;
        case JS_OR_ASSIGN: return JS_OR;
        case JS_COALESCE_ASSIGN: return JS_COALESCE;
        default: return JS_EOF;
    }
}

static inline js_token_kind js_compound_operator(js_token_kind kind) {
    switch (kind) {
        case JS_ADD_ASSIGN: return JS_PLUS;
        case JS_SUB_ASSIGN: return JS_MINUS;
        case JS_MUL_ASSIGN: return JS_STAR;
        case JS_DIV_ASSIGN: return JS_SLASH;
        case JS_REM_ASSIGN: return JS_PERCENT;
        case JS_POWER_ASSIGN: return JS_POWER;
        case JS_BIT_AND_ASSIGN: return JS_BIT_AND;
        case JS_BIT_OR_ASSIGN: return JS_BIT_OR;
        case JS_BIT_XOR_ASSIGN: return JS_BIT_XOR;
        case JS_LSHIFT_ASSIGN: return JS_LSHIFT;
        case JS_RSHIFT_ASSIGN: return JS_RSHIFT;
        case JS_URSHIFT_ASSIGN: return JS_URSHIFT;
        default: return JS_EOF;
    }
}

typedef struct {
    js_token_kind kind;
    size_t offset, length, units;
    double number;
    bool line_before;
} js_token;

struct js_string;
struct js_object;

/* Only runtime faults marked with js_raise can enter a catch block.
 * Keep them separate from terminal diagnostics and the caller's result. */
typedef struct {
    sb_script_status status;
    size_t offset;
    const char *message;
} js_exception;

typedef struct {
    const char *source;
    size_t length, cursor;
    sb_script_options limits;
    sb_script_result *result;
    sb_script_status status;
    js_exception pending;
    bool uncaught;
    const struct js_host *host;
} js_state;

typedef struct {
    sb_script_kind kind;
    unsigned short method; /* Host method identity when function == SIZE_MAX. */
    bool object_receiver; /* Direct method call on a GC-managed host object. */
    bool string_receiver; /* Direct intrinsic call retains a primitive string. */
    double number;
    size_t function;
    union {
        struct js_string *string;
        struct js_object *object;
        size_t instance; /* Script function expression identity. Zero for declarations. */
        size_t receiver; /* Host receiver identity, or zero when detached. */
    };
} js_value;

js_value js_binary(js_token_kind op, js_value left, js_value right);
uint32_t js_uint32_number(double n);
bool js_truthy(js_value value);
bool js_poll_cancel(js_state *s, size_t at);
bool js_fail(js_state *s, sb_script_status status, size_t offset, const char *message);
bool js_raise(js_state *s, sb_script_status status, size_t offset, const char *message);
bool js_utf8_next(const char *bytes, size_t length, size_t *position, uint32_t *value);
bool js_next(js_state *s, js_token *out);
bool js_decode_string(js_state *s, js_token token, uint16_t *out);
#endif
