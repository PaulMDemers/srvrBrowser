#include "program.h"
#include <stdlib.h>
#include <string.h>

static bool next(program *p) {
    return js_poll_cancel(&p->s, p->s.cursor) && js_next(&p->s, &p->current);
}

static bool syntax(program *p, const char *message) {
    return js_fail(&p->s, SB_SCRIPT_SYNTAX, p->current.offset, message);
}

static bool emit(program *p, instruction code) {
    if (p->count == p->capacity) {
        /* The token pre-scan is a sizing estimate, not a semantic limit:
         * nested array elements emit extra index and definition operations.
         * Grow only when needed, under a token-derived cap and the normal
         * memory, step and cancellation budgets. */
        size_t maximum = p->tokens > (SIZE_MAX - 16) / 16 ? SIZE_MAX : p->tokens * 16 + 16;
        if (p->capacity >= maximum)
            return js_fail(&p->s, SB_SCRIPT_LIMIT, code.offset, "instruction limit exceeded");
        size_t increment = p->capacity / 2;
        if (increment < 8) increment = 8;
        size_t capacity = maximum - p->capacity < increment ? maximum : p->capacity + increment;
        instruction *grown = js_reserve(p, capacity, sizeof(*grown), code.offset);
        if (!grown) return false;
        for (size_t i = 0; i < p->count;) {
            if (!js_step(&p->s, code.offset)) {
                p->live_bytes -= capacity * sizeof(*grown);
                free(grown);
                return false;
            }
            size_t n = p->count - i < 64 ? p->count - i : 64;
            memcpy(grown + i, p->code + i, n * sizeof(*grown));
            i += n;
        }
        p->live_bytes -= p->capacity * sizeof(*p->code);
        free(p->code);
        p->code = grown;
        p->capacity = capacity;
    }
    size_t inputs = 0, outputs = 0;
    switch (code.op) {
        case READ_NAME: case PUSH: case NEW_OBJECT: case NEW_ARRAY: case NEW_FUNCTION: outputs = 1; break;
        case BINARY: case DEFINE_PROPERTY: case STORE_PROPERTY: case READ_COMPUTED: case UPDATE_COMPUTED: inputs = 2; outputs = 1; break;
        case STORE_COMPUTED: case DEFINE_COMPUTED: inputs = 3; outputs = 1; break;
        case ARRAY_LITERAL_LENGTH: case UNARY: case VALUE_ONLY: case NORMALIZE_COMPUTED_KEY: case READ_PROPERTY: case STORE_NAME: case UPDATE_NAME: case UPDATE_PROPERTY: inputs = outputs = 1; break;
        case READ_PROPERTY_KEEP: inputs = 1; outputs = 2; break;
        case READ_COMPUTED_KEEP: inputs = 2; outputs = 3; break;
        case INITIALIZE: case COMPLETE: case DISCARD: case JUMP_FALSE: case SHORT_CIRCUIT: case SHORT_PROPERTY_ASSIGN: case SHORT_COMPUTED_ASSIGN: inputs = 1; break;
        case CALL: inputs = code.argc + 1; outputs = 1; break;
        case RETURN_VALUE: case THROW_VALUE: inputs = 1; break;
        case ENTER_BLOCK: case LEAVE_SCOPES: case CLEAR_VALUE: case JUMP: case FOR_OF_NEXT: case RETURN_VOID: break;
    }
    if (p->height < inputs)
        return js_fail(&p->s, SB_SCRIPT_INVALID, code.offset, "invalid compiler stack height");
    p->height = p->height - inputs + outputs;
    if (p->height > p->stack_size) p->stack_size = p->height;
    p->code[p->count++] = code;
    return true;
}

enum {
    PREC_ASSIGN = 1, PREC_OR, PREC_AND, PREC_BIT_OR, PREC_BIT_XOR, PREC_BIT_AND,
    PREC_EQUAL, PREC_RELATIONAL, PREC_SHIFT, PREC_ADD, PREC_MULTIPLY, PREC_POWER
};

static int precedence(js_token_kind kind) {
    switch (kind) {
        case JS_OR: case JS_COALESCE: return PREC_OR;
        case JS_AND: return PREC_AND;
        case JS_BIT_OR: return PREC_BIT_OR;
        case JS_BIT_XOR: return PREC_BIT_XOR;
        case JS_BIT_AND: return PREC_BIT_AND;
        case JS_EQ: case JS_NE: return PREC_EQUAL;
        case JS_LT: case JS_LE: case JS_GT: case JS_GE: return PREC_RELATIONAL;
        case JS_LSHIFT: case JS_RSHIFT: case JS_URSHIFT: return PREC_SHIFT;
        case JS_PLUS: case JS_MINUS: return PREC_ADD;
        case JS_STAR: case JS_SLASH: case JS_PERCENT: return PREC_MULTIPLY;
        case JS_POWER: return PREC_POWER;
        default: return 0;
    }
}

static bool restricted_name(program *p, js_token t) {
    return js_matches(p, t.offset, t.length, "eval") || js_matches(p, t.offset, t.length, "arguments");
}

static bool expression(program *p, int minimum, size_t depth);
static bool sequence(program *p, size_t depth, bool mark_value);
static bool function_body(program *p, size_t offset, size_t id, size_t depth);

static bool property_name(program *p) {
    return p->current.kind == JS_NAME &&
           !js_matches(p, p->current.offset, p->current.length, "__proto__");
}

/* After a dot ECMAScript accepts IdentifierName, including keywords. Keep
 * restricted prototype access and identifier declarations unchanged. */
static bool dot_property_name(program *p) {
    switch (p->current.kind) {
        case JS_NAME: return !js_matches(p, p->current.offset, p->current.length, "__proto__");
        case JS_RESERVED: case JS_LET: case JS_CONST: case JS_TRUE: case JS_FALSE: case JS_NULL:
        case JS_IF: case JS_ELSE: case JS_WHILE: case JS_FOR: case JS_DO: case JS_BREAK:
        case JS_CONTINUE: case JS_FUNCTION: case JS_RETURN: case JS_TRY: case JS_CATCH:
        case JS_THROW: case JS_TYPEOF: case JS_VOID: return true;
        default: return false;
    }
}

static bool object_literal(program *p, size_t depth) {
    if (!emit(p, (instruction){.op = NEW_OBJECT, .offset = p->current.offset}) || !next(p))
        return false;
    while (p->current.kind != JS_RBRACE) {
        if (p->current.kind == JS_LBRACKET) {
            size_t offset = p->current.offset;
            if (!next(p) || !expression(p, PREC_ASSIGN, depth + 1)) return false;
            if (p->current.kind != JS_RBRACKET) return syntax(p, "expected closing bracket");
            if (!emit(p, (instruction){.op = NORMALIZE_COMPUTED_KEY, .offset = offset}) || !next(p)) return false;
            if (p->current.kind != JS_COLON) return syntax(p, "expected colon");
            if (!next(p) || !expression(p, PREC_ASSIGN, depth + 1) ||
                !emit(p, (instruction){.op = DEFINE_COMPUTED, .offset = offset})) return false;
        } else if (p->current.kind == JS_STRING || p->current.kind == JS_NUMBER) {
            js_token key = p->current;
            if (!next(p)) return false;
            js_value literal = {.kind = SB_SCRIPT_NUMBER, .number = key.number};
            if (key.kind == JS_STRING) {
                if (!js_string_literal(p, key, &literal)) return false;
                if (js_is_prototype_key(literal.string)) {
                    js_release(p, literal);
                    return js_fail(&p->s, SB_SCRIPT_SYNTAX, key.offset, "unsupported prototype property");
                }
            }
            if (!emit(p, (instruction){.op = PUSH, .offset = key.offset, .literal = literal})) {
                js_release(p, literal);
                return false;
            }
            if (p->current.kind != JS_COLON) return syntax(p, "expected colon");
            if (!emit(p, (instruction){.op = NORMALIZE_COMPUTED_KEY, .offset = key.offset}) ||
                !next(p) || !expression(p, PREC_ASSIGN, depth + 1) ||
                !emit(p, (instruction){.op = DEFINE_COMPUTED, .offset = key.offset})) return false;
        } else {
            if (!property_name(p)) return syntax(p, "expected supported property name");
            js_token key = p->current;
            if (!next(p)) return false;
            if (p->current.kind == JS_COLON) {
                if (!next(p) || !expression(p, PREC_ASSIGN, depth + 1)) return false;
            } else {
                if (p->current.kind != JS_COMMA && p->current.kind != JS_RBRACE)
                    return syntax(p, "expected colon or shorthand property");
                if (!emit(p, (instruction){.op = READ_NAME, .offset = key.offset,
                                           .name = {.length = key.length, .scope = p->scope}})) return false;
            }
            if (!emit(p, (instruction){.op = DEFINE_PROPERTY, .offset = key.offset,
                                       .name = {.length = key.length}})) return false;
        }
        if (p->current.kind != JS_COMMA) break;
        if (!next(p)) return false;
    }
    if (p->current.kind != JS_RBRACE) return syntax(p, "expected closing brace");
    return next(p);
}

/* Elisions advance the final length without creating properties. */
static bool array_literal(program *p, size_t depth) {
    size_t offset = p->current.offset, index = 0;
    if (!emit(p, (instruction){.op = NEW_ARRAY, .offset = offset}) || !next(p)) return false;
    while (p->current.kind != JS_RBRACKET) {
        if (index >= UINT32_MAX) return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "array literal too long");
        if (p->current.kind == JS_COMMA) {
            ++index;
            if (!next(p)) return false;
            continue;
        }
        js_value number = {.kind = SB_SCRIPT_NUMBER, .number = (double)index++};
        if (!emit(p, (instruction){.op = PUSH, .offset = offset, .literal = number}) ||
            !expression(p, PREC_ASSIGN, depth + 1) ||
            !emit(p, (instruction){.op = DEFINE_COMPUTED, .offset = offset})) return false;
        if (p->current.kind != JS_COMMA) break;
        if (!next(p)) return false;
    }
    if (p->current.kind != JS_RBRACKET) return syntax(p, "expected closing bracket");
    if (!emit(p, (instruction){.op = ARRAY_LITERAL_LENGTH, .offset = offset, .slot = index})) return false;
    return next(p);
}

/* Both arms start at the height after popping the test. Only the selected
 * arm runs, and each must leave one value for the enclosing expression. */
static bool ternary(program *p, size_t depth) {
    size_t on_false = p->count, result_height = p->height;
    if (!emit(p, (instruction){.op = JUMP_FALSE, .offset = p->current.offset}) ||
        !next(p) || !expression(p, PREC_ASSIGN, depth + 1)) return false;
    if (p->current.kind != JS_COLON) return syntax(p, "expected colon");
    size_t end = p->count;
    if (!emit(p, (instruction){.op = JUMP, .offset = p->current.offset})) return false;
    p->code[on_false].target = p->count;
    p->height = result_height - 1;
    if (!next(p) || !expression(p, PREC_ASSIGN, depth + 1)) return false;
    p->code[end].target = p->count;
    return true;
}

/* The callee is already on the stack. Evaluate every argument in source
 * order before the call instruction checks whether the value is callable. */
static bool arguments(program *p, size_t depth) {
    instruction call = {.op = CALL, .offset = p->current.offset, .argc = 0};
    if (!next(p)) return false;
    while (p->current.kind != JS_RPAREN) {
        if (!expression(p, PREC_ASSIGN, depth + 1)) return false;
        ++call.argc;
        if (p->current.kind != JS_COMMA) break;
        if (!next(p)) return false;
    }
    if (p->current.kind != JS_RPAREN) return syntax(p, "expected closing parenthesis");
    return emit(p, call) && next(p);
}

/* The final read identifies the reference; replacing it preserves its base
 * evaluation and the compiler's stack accounting. */
static bool update_target(program *p, size_t start, js_token op, bool prefix) {
    if (p->count == start) return syntax(p, "invalid update target");
    instruction *read = &p->code[p->count - 1];
    /* A branch ending at this read's successor makes the whole expression
     * a value, even when its final instruction happens to read a property. */
    for (size_t i = start; i + 1 < p->count; ++i) {
        instruction *part = &p->code[i];
        if ((part->op == JUMP || part->op == JUMP_FALSE || part->op == SHORT_CIRCUIT) &&
            part->target == p->count) return syntax(p, "invalid update target");
    }
    if (read->op == READ_NAME && p->count == start + 1) {
        js_token name = {.offset = read->offset, .length = read->name.length};
        if (restricted_name(p, name)) return syntax(p, "invalid update target");
        read->op = UPDATE_NAME;
    } else if (read->op == READ_PROPERTY) read->op = UPDATE_PROPERTY;
    else if (read->op == READ_COMPUTED) read->op = UPDATE_COMPUTED;
    else return syntax(p, "invalid update target");
    read->token = prefix ? (op.kind == JS_INCREMENT ? JS_PRE_INCREMENT : JS_PRE_DECREMENT) : op.kind;
    return true;
}

static bool expression(program *p, int minimum, size_t depth) {
    js_token t = p->current;
    size_t expression_start = p->count;
    if (depth > p->s.limits.depth)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, t.offset, "expression depth exceeded");
    instruction code = {.op = PUSH, .offset = t.offset};
    switch (t.kind) {
        case JS_STRING: break; /* Decode after advancing the lexer. */
        case JS_NUMBER: code.literal = (js_value){.kind = SB_SCRIPT_NUMBER, .number = t.number}; break;
        case JS_NULL: code.literal = (js_value){.kind = SB_SCRIPT_NULL, .number = 0}; break;
        case JS_TRUE: case JS_FALSE:
            code.literal = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = t.kind == JS_TRUE};
            break;
        case JS_NAME:
            if (!next(p)) return false;
            code.name = (reference){.length = t.length, .scope = p->scope};
            if (minimum == PREC_ASSIGN &&
                (p->current.kind == JS_ASSIGN || js_compound_operator(p->current.kind) ||
                 js_logical_assignment(p->current.kind))) {
                if (restricted_name(p, t))
                    return js_fail(&p->s, SB_SCRIPT_SYNTAX, t.offset, "invalid assignment target");
                js_token op = p->current;
                js_token_kind binary = js_compound_operator(op.kind);
                js_token_kind logical = js_logical_assignment(op.kind);
                if ((binary || logical) && !emit(p, (instruction){.op = READ_NAME, .offset = t.offset,
                                                                  .name = code.name})) return false;
                size_t skip = p->count;
                if (logical && !emit(p, (instruction){.op = SHORT_CIRCUIT, .token = logical,
                                                       .offset = op.offset})) return false;
                if (!next(p) || !expression(p, PREC_ASSIGN, depth + 1)) return false;
                if (binary && !emit(p, (instruction){.op = BINARY, .token = binary,
                                                     .offset = op.offset})) return false;
                code.op = STORE_NAME;
                if (!emit(p, code)) return false;
                if (logical) p->code[skip].target = p->count;
                return true;
            }
            code.op = READ_NAME;
            break;
        case JS_FUNCTION:
            /* A non-global scope would require retaining its lexical cells. */
            if (p->scope) return syntax(p, "function expression requires script scope");
            if (!next(p)) return false;
            if (p->current.kind != JS_LPAREN) return syntax(p, "expected anonymous function");
            code.op = NEW_FUNCTION;
            code.slot = p->function_count++;
            if (!function_body(p, t.offset, code.slot, depth)) return false;
            break;
        case JS_LPAREN:
            if (!next(p) || !sequence(p, depth + 1, true)) return false;
            if (p->current.kind != JS_RPAREN) return syntax(p, "expected closing parenthesis");
            if (!next(p)) return false;
            break;
        case JS_LBRACE:
            if (!object_literal(p, depth)) return false;
            break;
        case JS_LBRACKET:
            if (!array_literal(p, depth)) return false;
            break;
        case JS_INCREMENT: case JS_DECREMENT: {
            size_t start = p->count;
            if (!next(p) || !expression(p, PREC_POWER + 1, depth + 1) ||
                !update_target(p, start, t, true)) return false;
            break;
        }
        case JS_BANG: case JS_BIT_NOT: case JS_PLUS: case JS_MINUS: case JS_TYPEOF: case JS_VOID: {
            size_t start = p->count;
            if (!next(p) || !expression(p, PREC_POWER + 1, depth + 1)) return false;
            /* Parentheses emit no instructions. Only a name on its own
             * permits a failed lookup, never a call, member or expression. */
            if (t.kind == JS_TYPEOF && p->count == start + 1 && p->code[start].op == READ_NAME)
                p->code[start].token = JS_TYPEOF;
            code.op = UNARY;
            code.token = t.kind;
            break;
        }
        default: return js_fail(&p->s, SB_SCRIPT_SYNTAX, t.offset, "expected expression");
    }
    if (code.op == PUSH && t.kind != JS_LPAREN && t.kind != JS_LBRACE && t.kind != JS_LBRACKET &&
        t.kind != JS_INCREMENT && t.kind != JS_DECREMENT && !next(p)) return false;
    if (t.kind == JS_STRING && !js_string_literal(p, t, &code.literal)) return false;
    if (t.kind != JS_LPAREN && t.kind != JS_LBRACE && t.kind != JS_LBRACKET &&
        t.kind != JS_INCREMENT && t.kind != JS_DECREMENT && !emit(p, code)) {
        if (t.kind == JS_STRING) js_release(p, code.literal);
        return false;
    }
    while (p->current.kind == JS_LPAREN || p->current.kind == JS_DOT ||
           p->current.kind == JS_LBRACKET) {
        if (p->current.kind == JS_LPAREN) {
            if (!arguments(p, depth)) return false;
        } else if (p->current.kind == JS_LBRACKET) {
            size_t offset = p->current.offset;
            if (!next(p) || !sequence(p, depth + 1, false)) return false;
            if (p->current.kind != JS_RBRACKET) return syntax(p, "expected closing bracket");
            if (!next(p)) return false;
            if (minimum == PREC_ASSIGN &&
                (p->current.kind == JS_ASSIGN || js_compound_operator(p->current.kind) ||
                 js_logical_assignment(p->current.kind))) {
                js_token op = p->current;
                js_token_kind binary = js_compound_operator(op.kind);
                js_token_kind logical = js_logical_assignment(op.kind);
                if ((binary || logical) &&
                    !emit(p, (instruction){.op = READ_COMPUTED_KEEP, .offset = offset})) return false;
                size_t skip = p->count;
                if (logical && !emit(p, (instruction){.op = SHORT_COMPUTED_ASSIGN,
                                                       .token = logical, .offset = op.offset})) return false;
                if (!next(p) || !expression(p, PREC_ASSIGN, depth + 1) ||
                    (binary && !emit(p, (instruction){.op = BINARY, .token = binary,
                                                     .offset = op.offset})) ||
                    !emit(p, (instruction){.op = STORE_COMPUTED, .offset = offset})) return false;
                if (logical) p->code[skip].target = p->count;
                return true;
            }
            if (!emit(p, (instruction){.op = READ_COMPUTED, .offset = offset, .token = p->current.kind})) return false;
        } else {
            if (!next(p)) return false;
            if (!dot_property_name(p)) return syntax(p, "expected supported property name");
            js_token key = p->current;
            if (!next(p)) return false;
            if (minimum == PREC_ASSIGN &&
                (p->current.kind == JS_ASSIGN || js_compound_operator(p->current.kind) ||
                 js_logical_assignment(p->current.kind))) {
                js_token op = p->current;
                js_token_kind binary = js_compound_operator(op.kind);
                js_token_kind logical = js_logical_assignment(op.kind);
                if ((binary || logical) && !emit(p, (instruction){.op = READ_PROPERTY_KEEP,
                        .offset = key.offset, .name = {.length = key.length}})) return false;
                size_t skip = p->count;
                if (logical && !emit(p, (instruction){.op = SHORT_PROPERTY_ASSIGN, .token = logical,
                                                       .offset = op.offset})) return false;
                if (!next(p) || !expression(p, PREC_ASSIGN, depth + 1) ||
                    (binary && !emit(p, (instruction){.op = BINARY, .token = binary,
                                                     .offset = op.offset})) ||
                    !emit(p, (instruction){.op = STORE_PROPERTY, .offset = key.offset,
                                           .name = {.length = key.length}})) return false;
                if (logical) p->code[skip].target = p->count;
                return true;
            }
            if (!emit(p, (instruction){.op = READ_PROPERTY, .offset = key.offset,
                                       .token = p->current.kind, .name = {.length = key.length}})) return false;
        }
    }
    if ((p->current.kind == JS_INCREMENT || p->current.kind == JS_DECREMENT) &&
        !p->current.line_before) {
        js_token op = p->current;
        if (!update_target(p, expression_start, op, false) || !next(p)) return false;
    }
    js_token_kind logical = JS_EOF;
    while (precedence(p->current.kind) >= minimum) {
        js_token op = p->current;
        if (op.kind == JS_POWER && (t.kind == JS_BANG || t.kind == JS_BIT_NOT || t.kind == JS_PLUS ||
            t.kind == JS_MINUS || t.kind == JS_TYPEOF || t.kind == JS_VOID))
            return syntax(p, "parenthesize unary exponentiation base");
        if (op.kind == JS_AND || op.kind == JS_OR || op.kind == JS_COALESCE) {
            /* Coalescing excludes both logical operators on either side
             * unless parentheses start a fresh expression. */
            if (logical != JS_EOF && (logical == JS_COALESCE) != (op.kind == JS_COALESCE))
                return syntax(p, "parenthesize mixed logical and coalescing operators");
            logical = op.kind;
            int right = op.kind == JS_OR ? PREC_AND : PREC_BIT_OR;
            size_t skip = p->count;
            if (!emit(p, (instruction){.op = SHORT_CIRCUIT, .token = op.kind, .offset = op.offset}) ||
                !next(p) || !expression(p, right, depth + 1)) return false;
            p->code[skip].target = p->count;
            continue;
        }
        int right = precedence(op.kind) + (op.kind != JS_POWER);
        if (!next(p) || !expression(p, right, depth + 1) ||
            !emit(p, (instruction){.op = BINARY, .token = op.kind, .offset = op.offset}))
            return false;
    }
    if (minimum == PREC_ASSIGN && p->current.kind == JS_QUESTION) return ternary(p, depth);
    return true;
}

static bool bind_name(program *p, bool immutable, bool function, size_t *index) {
    js_token name = p->current;
    js_value ignored;
    if (name.kind != JS_NAME || restricted_name(p, name) ||
        (!p->scope && js_builtin(p, name.offset, name.length, &ignored) &&
         !js_matches(p, name.offset, name.length, "Array")))
        return syntax(p, "invalid binding name");
    size_t slot = p->used, bucket = 0;
    size_t existing;
    if (slot >= p->slots)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, name.offset, "binding limit exceeded");
    if (!js_lookup(p, name.offset, name.length, p->scope, false, &bucket, &existing)) return false;
    if (existing) {
        /* At script scope the last same-name function declaration wins.
         * Lexical declarations and parameters never allow duplicates. */
        if (!function || !p->bindings[existing - 1].function_declaration)
            return syntax(p, "duplicate declaration");
        *index = existing - 1;
        return true;
    }
    *index = slot;
    p->bindings[slot] = (binding){.offset = name.offset, .length = name.length,
                                  .scope = p->scope, .next = p->buckets[bucket],
                                  .immutable = immutable, .function_declaration = function};
    if (p->compiling) p->bindings[slot].local = ++p->compiling->locals;
    p->buckets[bucket] = ++p->used;
    if (p->scope) {
        instruction *entry = &p->code[p->scope - 1];
        p->bindings[slot].sibling = entry->block.first;
        entry->block.first = slot + 1;
    }
    return true;
}

static bool declaration_item(program *p, size_t depth, bool immutable) {
    size_t slot;
    if (!bind_name(p, immutable, false, &slot)) return false;
    js_token name = p->current;
    if (!next(p)) return false;
    if (p->current.kind == JS_ASSIGN) {
        if (!next(p) || !expression(p, PREC_ASSIGN, depth)) return false;
    } else {
        if (immutable) return syntax(p, "missing constant initializer");
        if (!emit(p, (instruction){.op = PUSH, .offset = name.offset,
                                    .literal = {.kind = SB_SCRIPT_UNDEFINED, .number = 0}})) return false;
    }
    return emit(p, (instruction){.op = INITIALIZE, .offset = name.offset, .slot = slot});
}

static bool declaration(program *p, size_t depth) {
    bool immutable = p->current.kind == JS_CONST;
    if (!next(p) || !declaration_item(p, depth, immutable)) return false;
    while (p->current.kind == JS_COMMA)
        if (!next(p) || !declaration_item(p, depth, immutable)) return false;
    return true;
}

static bool statement(program *p, size_t depth, bool allow_declaration);

/* Start at the opening brace and leave the closing brace current so callers
 * can patch control flow before advancing. The scope is already entered. */
static bool block_body(program *p, size_t depth, size_t parent) {
    if (!next(p)) return false;
    while (p->current.kind != JS_RBRACE) {
        if (p->current.kind == JS_EOF) return syntax(p, "expected closing brace");
        if (!statement(p, depth + 1, true)) return false;
    }
    if (!emit(p, (instruction){.op = LEAVE_SCOPES, .offset = p->current.offset,
                               .unwind = {p->scope, parent}})) return false;
    p->scope = parent;
    return true;
}

static bool block(program *p, size_t depth) {
    size_t parent = p->scope;
    if (!emit(p, (instruction){.op = ENTER_BLOCK, .offset = p->current.offset,
                               .block = {.parent = parent}})) return false;
    p->scope = p->count;
    return block_body(p, depth, parent) && next(p);
}

/* The catch block's entry receives the thrown value as its only operand.
 * Its binding shares the body scope, so a lexical redeclaration is rejected. */
static bool try_catch(program *p, size_t depth) {
    size_t offset = p->current.offset;
    if (!next(p)) return false;
    if (p->current.kind != JS_LBRACE) return syntax(p, "expected try block");
    if (depth >= p->s.limits.depth)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, p->current.offset, "statement depth exceeded");
    if (!emit(p, (instruction){.op = CLEAR_VALUE, .offset = offset})) return false;
    size_t protected_entry = p->count;
    if (!block(p, depth + 1)) return false;
    if (p->current.kind != JS_CATCH) return syntax(p, "expected catch");
    size_t skip = p->count;
    if (!emit(p, (instruction){.op = JUMP, .offset = p->current.offset}) || !next(p)) return false;
    if (p->current.kind != JS_LPAREN) return syntax(p, "expected catch parameter");
    if (!next(p)) return false;
    size_t parent = p->scope, handler = p->count;
    if (!emit(p, (instruction){.op = ENTER_BLOCK, .offset = p->current.offset,
                               .block = {.parent = parent}})) return false;
    p->code[protected_entry].block.handler = handler;
    p->scope = p->count;
    size_t slot;
    if (!bind_name(p, false, false, &slot)) return false;
    size_t name_offset = p->current.offset;
    if (!next(p)) return false;
    if (p->current.kind != JS_RPAREN) return syntax(p, "expected closing parenthesis");
    if (!next(p)) return false;
    if (p->current.kind != JS_LBRACE) return syntax(p, "expected catch block");
    p->height = 1;
    if (p->stack_size < p->height) p->stack_size = p->height;
    if (!emit(p, (instruction){.op = INITIALIZE, .offset = name_offset, .slot = slot}) ||
        !block_body(p, depth + 1, parent)) return false;
    p->code[skip].target = p->count;
    return next(p);
}

/* Both statements start with an undefined result. While jumps back to
 * the test, preserving the last value from the body across iterations. */
static bool conditional(program *p, size_t depth) {
    js_token keyword = p->current;
    if (!next(p)) return false;
    if (p->current.kind != JS_LPAREN) return syntax(p, "expected opening parenthesis");
    if (!emit(p, (instruction){.op = CLEAR_VALUE, .offset = keyword.offset})) return false;
    size_t test = p->count;
    if (!next(p) || !sequence(p, depth + 1, false)) return false;
    if (p->current.kind != JS_RPAREN) return syntax(p, "expected closing parenthesis");
    size_t on_false = p->count;
    if (!emit(p, (instruction){.op = JUMP_FALSE, .offset = keyword.offset, .target = 0}) || !next(p))
        return false;
    if (keyword.kind == JS_WHILE) {
        loop_context outer = p->loop;
        p->loop = (loop_context){.test = test, .scope = p->scope, .exits = on_false + 1, .active = true};
        if (!statement(p, depth + 1, false) ||
            !emit(p, (instruction){.op = JUMP, .offset = keyword.offset, .target = test}))
            return false;
        /* The false branch and every break in this loop share an exit. */
        while (p->loop.exits) {
            instruction *jump = &p->code[p->loop.exits - 1];
            p->loop.exits = jump->target;
            jump->target = p->count;
        }
        p->loop = outer;
        return true;
    }
    if (!statement(p, depth + 1, false)) return false;
    if (p->current.kind == JS_ELSE) {
        size_t skip_else = p->count;
        if (!emit(p, (instruction){.op = JUMP, .offset = p->current.offset})) return false;
        p->code[on_false].target = p->count;
        if (!next(p) || !statement(p, depth + 1, false)) return false;
        p->code[skip_else].target = p->count;
        return true;
    }
    p->code[on_false].target = p->count;
    return true;
}

/* A comma evaluates and discards each left value. In parentheses, mark the
 * resulting value so it cannot become an update target merely because the
 * final operand happened to be a property reference. */
static bool sequence(program *p, size_t depth, bool mark_value) {
    if (!expression(p, PREC_ASSIGN, depth)) return false;
    bool comma = false;
    size_t offset = p->current.offset;
    while (p->current.kind == JS_COMMA) {
        comma = true;
        offset = p->current.offset;
        if (!emit(p, (instruction){.op = DISCARD, .offset = offset}) ||
            !next(p) || !expression(p, PREC_ASSIGN, depth)) return false;
    }
    return !comma || !mark_value || emit(p, (instruction){.op = VALUE_ONLY, .offset = offset});
}

/* `of` remains an ordinary identifier outside a lexical loop header. */
static bool lexical_for_of(program *p) {
    if (p->current.kind != JS_LET && p->current.kind != JS_CONST) return false;
    js_state scan = p->s; sb_script_result ignored = {0}; scan.result = &ignored;
    js_token name, word;
    return js_next(&scan, &name) && name.kind == JS_NAME && js_next(&scan, &word) &&
           word.kind == JS_NAME && js_matches(p, word.offset, word.length, "of");
}
static bool hidden_loop_binding(program *p, size_t offset, size_t *out) {
    if (p->used >= p->slots) return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "binding limit exceeded");
    size_t slot = p->used++;
    p->bindings[slot] = (binding){.scope = p->scope};
    if (p->compiling) p->bindings[slot].local = ++p->compiling->locals;
    instruction *entry = &p->code[p->scope - 1];
    p->bindings[slot].sibling = entry->block.first;
    entry->block.first = slot + 1;
    *out = slot;
    return true;
}
static bool for_of_loop(program *p, size_t depth, size_t offset, size_t parent, bool immutable) {
    if (!emit(p, (instruction){.op = ENTER_BLOCK, .offset = offset, .block = {.parent = parent}})) return false;
    p->scope = p->count;
    if (!next(p)) return false; /* lexical name */
    size_t binding, source, cursor;
    if (!bind_name(p, immutable, false, &binding) || !next(p)) return false;
    if (p->current.kind != JS_NAME || !js_matches(p, p->current.offset, p->current.length, "of"))
        return syntax(p, "expected of");
    if (!hidden_loop_binding(p, offset, &source) || !hidden_loop_binding(p, offset, &cursor) ||
        !next(p) || !expression(p, PREC_ASSIGN, depth + 1)) return false;
    if (p->current.kind != JS_RPAREN) return syntax(p, "expected closing parenthesis");
    if (!emit(p, (instruction){.op = INITIALIZE, .offset = offset, .slot = source}) ||
        !emit(p, (instruction){.op = PUSH, .offset = offset, .literal = {.kind = SB_SCRIPT_NUMBER, .number = 0}}) ||
        !emit(p, (instruction){.op = INITIALIZE, .offset = offset, .slot = cursor})) return false;
    size_t test = p->count;
    if (!emit(p, (instruction){.op = FOR_OF_NEXT, .offset = offset,
                               .for_of = {.source = source, .cursor = cursor, .binding = binding}}) || !next(p)) return false;
    loop_context outer = p->loop;
    p->loop = (loop_context){.test = test, .scope = p->scope, .active = true};
    if (!statement(p, depth + 1, false) ||
        !emit(p, (instruction){.op = JUMP, .offset = offset, .target = test})) return false;
    p->code[test].for_of.target = p->count;
    while (p->loop.exits) {
        instruction *jump = &p->code[p->loop.exits - 1];
        p->loop.exits = jump->target;
        jump->target = p->count;
    }
    p->loop = outer;
    if (!emit(p, (instruction){.op = LEAVE_SCOPES, .offset = offset, .unwind = {p->scope, parent}})) return false;
    p->scope = parent;
    return true;
}

static bool for_loop(program *p, size_t depth) {
    size_t offset = p->current.offset, parent = p->scope;
    if (!next(p)) return false;
    if (p->current.kind != JS_LPAREN) return syntax(p, "expected opening parenthesis");
    if (!emit(p, (instruction){.op = CLEAR_VALUE, .offset = offset}) || !next(p)) return false;
    bool lexical = p->current.kind == JS_LET || p->current.kind == JS_CONST;
    if (lexical && lexical_for_of(p))
        return for_of_loop(p, depth, offset, parent, p->current.kind == JS_CONST);
    if (lexical) {
        bool immutable = p->current.kind == JS_CONST;
        if (!emit(p, (instruction){.op = ENTER_BLOCK, .offset = offset,
                                   .block = {.parent = parent}})) return false;
        p->scope = p->count;
        if (!next(p) || !declaration_item(p, depth + 1, immutable)) return false;
        while (p->current.kind == JS_COMMA) {
            if (!next(p) || !declaration_item(p, depth + 1, immutable)) return false;
        }
    } else if (p->current.kind != JS_SEMI) {
        if (!sequence(p, depth + 1, false) ||
            !emit(p, (instruction){.op = DISCARD, .offset = offset})) return false;
    }
    if (p->current.kind != JS_SEMI) return syntax(p, "expected semicolon");
    if (!next(p)) return false;
    size_t test = p->count;
    if (p->current.kind == JS_SEMI) {
        if (!emit(p, (instruction){.op = PUSH, .offset = offset,
                                   .literal = {.kind = SB_SCRIPT_BOOLEAN, .number = 1}})) return false;
    } else if (!sequence(p, depth + 1, false)) return false;
    if (p->current.kind != JS_SEMI) return syntax(p, "expected semicolon");
    size_t on_false = p->count;
    if (!emit(p, (instruction){.op = JUMP_FALSE, .offset = offset}) ||
        !next(p)) return false;
    size_t to_body = p->count;
    if (!emit(p, (instruction){.op = JUMP, .offset = offset})) return false;
    size_t update = p->count;
    if (p->current.kind != JS_RPAREN &&
        (!sequence(p, depth + 1, false) ||
         !emit(p, (instruction){.op = DISCARD, .offset = offset}))) return false;
    if (p->current.kind != JS_RPAREN) return syntax(p, "expected closing parenthesis");
    if (!emit(p, (instruction){.op = JUMP, .offset = offset, .target = test}) || !next(p)) return false;
    p->code[to_body].target = p->count;
    loop_context outer = p->loop;
    p->loop = (loop_context){.test = update, .scope = p->scope, .exits = on_false + 1, .active = true};
    if (!statement(p, depth + 1, false) ||
        !emit(p, (instruction){.op = JUMP, .offset = offset, .target = update})) return false;
    while (p->loop.exits) {
        instruction *jump = &p->code[p->loop.exits - 1];
        p->loop.exits = jump->target;
        jump->target = p->count;
    }
    p->loop = outer;
    if (lexical) {
        if (!emit(p, (instruction){.op = LEAVE_SCOPES, .offset = offset,
                                   .unwind = {p->scope, parent}})) return false;
        p->scope = parent;
    }
    return true;
}

/* Continue must enter the test, whose address is not known until the body
 * has been compiled. Breaks and continues each have their own patch chain. */
static bool do_loop(program *p, size_t depth) {
    size_t offset = p->current.offset;
    if (!emit(p, (instruction){.op = CLEAR_VALUE, .offset = offset}) || !next(p)) return false;
    size_t body = p->count;
    loop_context outer = p->loop;
    p->loop = (loop_context){.scope = p->scope, .active = true, .pending_test = true};
    if (!statement(p, depth + 1, false)) return false;
    if (p->current.kind != JS_WHILE) return syntax(p, "expected while after do body");
    size_t test = p->count;
    while (p->loop.continues) {
        instruction *jump = &p->code[p->loop.continues - 1];
        p->loop.continues = jump->target;
        jump->target = test;
    }
    if (!next(p)) return false;
    if (p->current.kind != JS_LPAREN) return syntax(p, "expected opening parenthesis");
    if (!next(p) || !sequence(p, depth + 1, false)) return false;
    if (p->current.kind != JS_RPAREN) return syntax(p, "expected closing parenthesis");
    size_t on_false = p->count;
    if (!emit(p, (instruction){.op = JUMP_FALSE, .offset = offset}) ||
        !emit(p, (instruction){.op = JUMP, .offset = offset, .target = body}) ||
        !next(p)) return false;
    if (p->current.kind != JS_SEMI) return syntax(p, "expected semicolon");
    p->code[on_false].target = p->count;
    while (p->loop.exits) {
        instruction *jump = &p->code[p->loop.exits - 1];
        p->loop.exits = jump->target;
        jump->target = p->count;
    }
    p->loop = outer;
    return next(p);
}

static bool statement(program *p, size_t depth, bool allow_declaration) {
    if (depth > p->s.limits.depth)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, p->current.offset, "statement depth exceeded");
    switch (p->current.kind) {
        case JS_SEMI: return next(p);
        case JS_FUNCTION: return syntax(p, "function declaration requires script scope");
        case JS_LBRACE: return block(p, depth);
        case JS_IF: case JS_WHILE: return conditional(p, depth);
        case JS_FOR: return for_loop(p, depth);
        case JS_DO: return do_loop(p, depth);
        case JS_TRY: return try_catch(p, depth);
        case JS_THROW: {
            size_t offset = p->current.offset;
            if (!next(p)) return false;
            if (p->current.line_before) return syntax(p, "newline after throw");
            if (!sequence(p, depth, false)) return false;
            if (p->current.kind != JS_SEMI) return syntax(p, "expected semicolon");
            if (!emit(p, (instruction){.op = THROW_VALUE, .offset = offset})) return false;
            break;
        }
        case JS_BREAK: case JS_CONTINUE: {
            if (!p->loop.active) return syntax(p, "loop control outside loop");
            bool stop = p->current.kind == JS_BREAK;
            size_t offset = p->current.offset;
            if (!next(p)) return false;
            if (p->current.kind != JS_SEMI) return syntax(p, "expected semicolon");
            /* A direct jump bypasses closing braces. Release just the
             * scopes between this statement and the nearest loop. */
            if (p->scope != p->loop.scope &&
                !emit(p, (instruction){.op = LEAVE_SCOPES, .offset = offset,
                                       .unwind = {p->scope, p->loop.scope}})) return false;
            if (!emit(p, (instruction){.op = JUMP, .offset = offset,
                                       .target = stop ? p->loop.exits : p->loop.pending_test ?
                                                 p->loop.continues : p->loop.test})) return false;
            if (stop) p->loop.exits = p->count;
            else if (p->loop.pending_test) p->loop.continues = p->count;
            break;
        }
        case JS_RETURN: {
            if (!p->compiling) return syntax(p, "return outside function");
            size_t offset = p->current.offset;
            if (!next(p)) return false;
            bool value = p->current.kind != JS_SEMI;
            if (value) {
                if (p->current.line_before) return syntax(p, "expected semicolon after return");
                if (!sequence(p, depth, false)) return false;
                if (p->current.kind != JS_SEMI) return syntax(p, "expected semicolon");
            }
            if (!emit(p, (instruction){.op = value ? RETURN_VALUE : RETURN_VOID, .offset = offset}))
                return false;
            break;
        }
        case JS_LET: case JS_CONST:
            if (!allow_declaration) return syntax(p, "lexical declaration requires a block");
            if (!declaration(p, depth)) return false;
            if (p->current.kind != JS_SEMI) return syntax(p, "expected semicolon");
            break;
        default:
            if (!sequence(p, depth, false)) return false;
            if (p->current.kind != JS_SEMI) return syntax(p, "expected semicolon");
            if (!emit(p, (instruction){.op = COMPLETE, .offset = p->current.offset})) return false;
            break;
    }
    return next(p);
}

/* The caller consumes the function keyword and any declaration name.
 * Jump over the body during script execution. Calls start inside its scope.
 * A function in an argument list can have live outer operands, and a loop
 * around the expression must never be a break target inside the body. */
static bool function_body(program *p, size_t offset, size_t id, size_t depth) {
    size_t skip = p->count;
    if (!emit(p, (instruction){.op = JUMP, .offset = offset}) ||
        !emit(p, (instruction){.op = ENTER_BLOCK, .offset = offset, .block = {0}})) return false;
    p->scope = p->count;
    routine *fn = p->compiling = &p->functions[id];
    fn->start = p->count;
    if (!next(p)) return false;
    while (p->current.kind != JS_RPAREN) {
        size_t parameter;
        if (!bind_name(p, false, false, &parameter) || !next(p)) return false;
        ++fn->parameters;
        if (p->current.kind != JS_COMMA) break;
        if (!next(p)) return false;
    }
    if (p->current.kind != JS_RPAREN) return syntax(p, "expected closing parenthesis");
    if (!next(p)) return false;
    if (p->current.kind != JS_LBRACE) return syntax(p, "expected function body");
    if (!next(p)) return false;
    size_t script_stack = p->stack_size, script_height = p->height;
    loop_context outer = p->loop;
    p->loop = (loop_context){0};
    p->height = p->stack_size = 0;
    while (p->current.kind != JS_RBRACE) {
        if (p->current.kind == JS_EOF) return syntax(p, "expected closing brace");
        if (!statement(p, depth + 1, true)) return false;
    }
    if (!emit(p, (instruction){.op = RETURN_VOID, .offset = p->current.offset})) return false;
    fn->stack_size = p->stack_size;
    p->stack_size = script_stack;
    p->height = script_height;
    p->loop = outer;
    p->code[skip].target = p->count;
    p->scope = 0;
    p->compiling = NULL;
    return next(p);
}

static bool function_declaration(program *p) {
    size_t offset = p->current.offset, slot;
    if (!p->s.limits.depth)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "statement depth exceeded");
    if (!next(p) || !bind_name(p, false, true, &slot) || !next(p)) return false;
    if (p->current.kind != JS_LPAREN) return syntax(p, "expected parameter list");
    size_t id = p->function_count++;
    p->bindings[slot].global = (cell){.initialized = true,
        .value = {.kind = SB_SCRIPT_FUNCTION, .function = id, .instance = 0}};
    return function_body(p, offset, id, 1);
}

/* Validate even unreachable statements before executing any instructions. */
bool js_compile(program *p) {
    if (!next(p)) return false;
    while (p->current.kind != JS_EOF) {
        if (p->current.kind == JS_FUNCTION) {
            if (!function_declaration(p)) return false;
        } else if (!statement(p, 1, true)) return false;
    }
    if (p->stack_size)
        p->root.stack = js_reserve(p, p->stack_size, sizeof(js_value), 0);
    return !p->stack_size || p->root.stack;
}
