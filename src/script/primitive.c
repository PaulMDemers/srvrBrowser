#include "program.h"
#include <math.h>

static double number(js_value value) {
    switch (value.kind) {
        case SB_SCRIPT_NUMBER: return value.number;
        case SB_SCRIPT_BOOLEAN: return value.number != 0.0 ? 1.0 : 0.0;
        case SB_SCRIPT_NULL: return 0.0;
        case SB_SCRIPT_UNDEFINED: return NAN;
        case SB_SCRIPT_OBJECT: case SB_SCRIPT_FUNCTION: case SB_SCRIPT_STRING: return NAN;
    }
    return NAN;
}

bool js_truthy(js_value value) {
    switch (value.kind) {
        case SB_SCRIPT_NUMBER: return value.number != 0.0 && !isnan(value.number);
        case SB_SCRIPT_BOOLEAN: return value.number != 0.0;
        case SB_SCRIPT_OBJECT: case SB_SCRIPT_FUNCTION: return true;
        case SB_SCRIPT_STRING: return value.string->length != 0;
        case SB_SCRIPT_NULL:
        case SB_SCRIPT_UNDEFINED: return false;
    }
    return false;
}

static js_value numeric(double value) {
    return (js_value){.kind = SB_SCRIPT_NUMBER, .number = value};
}

static js_value boolean(bool value) {
    return (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = value ? 1.0 : 0.0};
}

static bool equal(js_value left, js_value right) {
    if (left.kind != right.kind) return false;
    switch (left.kind) {
        case SB_SCRIPT_NUMBER: return left.number == right.number;
        case SB_SCRIPT_BOOLEAN: return js_truthy(left) == js_truthy(right);
        case SB_SCRIPT_OBJECT: return left.object == right.object;
        case SB_SCRIPT_FUNCTION:
            if (left.function != right.function) return false;
            return left.function == SIZE_MAX ? left.method == right.method
                                             : left.instance == right.instance;
        case SB_SCRIPT_STRING: return false; /* Handled by js_string_binary. */
        case SB_SCRIPT_NULL:
        case SB_SCRIPT_UNDEFINED: return true;
    }
    return false;
}

static const char *type_name(sb_script_kind kind) {
    switch (kind) {
        case SB_SCRIPT_UNDEFINED: return "undefined";
        case SB_SCRIPT_NULL: case SB_SCRIPT_OBJECT: return "object";
        case SB_SCRIPT_BOOLEAN: return "boolean";
        case SB_SCRIPT_NUMBER: return "number";
        case SB_SCRIPT_STRING: return "string";
        case SB_SCRIPT_FUNCTION: return "function";
    }
    return "undefined";
}

bool js_unary(program *p, const instruction *code, js_value operand, js_value *out) {
    switch (code->token) {
        case JS_TYPEOF:
            return js_ascii_string(p, type_name(operand.kind), code->offset, out);
        case JS_VOID:
            *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
            return true;
        case JS_BANG:
            *out = boolean(!js_truthy(operand));
            return true;
        case JS_PLUS: case JS_MINUS: {
            if (operand.kind == SB_SCRIPT_FUNCTION || operand.kind == SB_SCRIPT_OBJECT)
                return js_fail(&p->s, SB_SCRIPT_TYPE, code->offset, "unsupported numeric conversion");
            double n;
            if (operand.kind == SB_SCRIPT_STRING) {
                if (!js_string_number(p, operand.string, code->offset, &n)) return false;
            } else n = number(operand);
            *out = numeric(code->token == JS_MINUS ? -n : n);
            return true;
        }
        default:
            return js_fail(&p->s, SB_SCRIPT_INVALID, code->offset, "invalid unary operator");
    }
}

js_value js_binary(js_token_kind op, js_value left, js_value right) {
    if (op == JS_EQ) return boolean(equal(left, right));
    if (op == JS_NE) return boolean(!equal(left, right));
    double a = number(left), b = number(right);
    switch (op) {
        case JS_PLUS: return numeric(a + b);
        case JS_MINUS: return numeric(a - b);
        case JS_STAR: return numeric(a * b);
        case JS_POWER:
            /* ECMAScript differs from C pow for NaN exponents and ±1 to
             * infinite powers. A zero exponent wins over a NaN base. */
            if (isnan(b)) return numeric(NAN);
            if (b == 0.0) return numeric(1.0);
            if (isinf(b) && fabs(a) == 1.0) return numeric(NAN);
            return numeric(pow(a, b));
        case JS_SLASH:
            if (b == 0.0) {
                if (a == 0.0 || isnan(a)) return numeric(NAN);
                return numeric(copysign(INFINITY, signbit(a) != signbit(b) ? -1.0 : 1.0));
            }
            return numeric(a / b);
        case JS_PERCENT:
            if (isnan(a) || isnan(b) || isinf(a) || b == 0.0) return numeric(NAN);
            if (isinf(b)) return numeric(a);
            return numeric(fmod(a, b));
        case JS_LT: return boolean(a < b);
        case JS_LE: return boolean(a <= b);
        case JS_GT: return boolean(a > b);
        case JS_GE: return boolean(a >= b);
        default: return numeric(NAN);
    }
}
