#ifndef SB_SCRIPT_PROGRAM_H
#define SB_SCRIPT_PROGRAM_H

#include "internal.h"

/* The compiler emits stack instructions with absolute jump targets.
 * Execution and cleanup are iterative. A realm keeps the compiled code. */
typedef enum {
    PUSH, READ_NAME, STORE_NAME, INITIALIZE, UNARY, BINARY, COMPLETE, DISCARD, VALUE_ONLY,
    ENTER_BLOCK, LEAVE_SCOPES, CLEAR_VALUE, JUMP, JUMP_FALSE, FOR_OF_NEXT, SHORT_CIRCUIT, SHORT_PROPERTY_ASSIGN, SHORT_COMPUTED_ASSIGN,
    CALL, RETURN_VALUE, RETURN_VOID, THROW_VALUE,
    NEW_OBJECT, NEW_ARRAY, ARRAY_LITERAL_LENGTH, DEFINE_PROPERTY, READ_PROPERTY, READ_PROPERTY_KEEP, STORE_PROPERTY, READ_COMPUTED, READ_COMPUTED_KEEP, STORE_COMPUTED, NORMALIZE_COMPUTED_KEY, DEFINE_COMPUTED, NEW_FUNCTION, UPDATE_NAME, UPDATE_PROPERTY, UPDATE_COMPUTED
} operation;

/* Scope zero is the script. Each block is identified by the one-based
 * position of its ENTER_BLOCK instruction. Binding chains are one-based. */
typedef struct {
    size_t length, scope, cached;
} reference;

typedef struct {
    operation op;
    js_token_kind token;
    size_t offset;
    union {
        js_value literal;
        reference name;
        struct { size_t parent, first, handler; } block;
        struct { size_t from, until; } unwind;
        struct { size_t source, cursor, binding, target; } for_of;
        size_t target; /* Zero-based instruction index, or count for exit. */
        size_t argc;
        size_t slot;   /* Zero-based lexical declaration index. */
    };
} instruction;

typedef struct {
    bool initialized;
    js_value value;
} cell;

typedef struct {
    size_t offset, length, scope, next, sibling;
    bool immutable, function_declaration;
    size_t local; /* One-based slot in the current invocation, or zero for script storage. */
    cell global;
} binding;

typedef struct {
    size_t start, parameters, locals, stack_size;
} routine;

typedef struct js_string {
    size_t refs, length;
    uint16_t units[];
} js_string;

typedef struct frame {
    struct frame *caller;
    size_t pc, top, depth, frame_bytes, local_count, scope;
    js_value *stack;
    cell *locals;
    js_value completion;
} frame;

typedef struct {
    size_t test, scope;
    size_t exits; /* One-based chain of jumps awaiting the loop end. */
    size_t continues; /* Forward jumps to a do-while test. */
    bool active, pending_test;
} loop_context;

/* Optional host hooks. The standalone library has no dependency on a
 * view or its toolkit. */
/* Reserved internal function IDs are never emitted for script routines. */
#define JS_INTRINSIC_FUNCTION (SIZE_MAX - 1)
enum { JS_INTRINSIC_ARRAY = 1, JS_INTRINSIC_IS_ARRAY = 2, JS_INTRINSIC_ARRAY_PUSH = 3, JS_INTRINSIC_ARRAY_POP = 4, JS_INTRINSIC_ARRAY_INCLUDES = 5, JS_INTRINSIC_ARRAY_INDEX_OF = 6, JS_INTRINSIC_ARRAY_SLICE = 7, JS_INTRINSIC_ARRAY_JOIN = 8, JS_INTRINSIC_ARRAY_FROM = 9, JS_INTRINSIC_ARRAY_AT = 10, JS_INTRINSIC_ARRAY_REVERSE = 11, JS_INTRINSIC_ARRAY_CONCAT = 12, JS_INTRINSIC_STRING_AT = 13, JS_INTRINSIC_STRING_CODE_POINT_AT = 14, JS_INTRINSIC_STRING_STARTS_WITH = 15, JS_INTRINSIC_STRING_ENDS_WITH = 16, JS_INTRINSIC_STRING_INCLUDES = 17, JS_INTRINSIC_STRING_INDEX_OF = 18, JS_INTRINSIC_STRING_LAST_INDEX_OF = 19, JS_INTRINSIC_STRING_SLICE = 20, JS_INTRINSIC_STRING_SUBSTRING = 21, JS_INTRINSIC_STRING_CHAR_AT = 22, JS_INTRINSIC_STRING_CHAR_CODE_AT = 23, JS_INTRINSIC_STRING_SPLIT = 24, JS_INTRINSIC_STRING_TRIM = 25, JS_INTRINSIC_STRING_TRIM_START = 26, JS_INTRINSIC_STRING_TRIM_END = 27, JS_INTRINSIC_STRING_REPLACE = 28, JS_INTRINSIC_STRING_REPLACE_ALL = 29, JS_INTRINSIC_STRING_PAD_START = 30, JS_INTRINSIC_STRING_PAD_END = 31, JS_INTRINSIC_STRING_CONCAT = 32, JS_INTRINSIC_ARRAY_FILL = 33, JS_INTRINSIC_ARRAY_LAST_INDEX_OF = 34, JS_INTRINSIC_STRING_REPEAT = 35, JS_INTRINSIC_ARRAY_TO_REVERSED = 36, JS_INTRINSIC_ARRAY_WITH = 37, JS_INTRINSIC_ARRAY_COPY_WITHIN = 38, JS_INTRINSIC_STRING_IS_WELL_FORMED = 39, JS_INTRINSIC_STRING_TO_WELL_FORMED = 40, JS_INTRINSIC_ARRAY_SHIFT = 41 };
enum { JS_INTRINSIC_ARRAY_UNSHIFT = 42, JS_INTRINSIC_ARRAY_TO_SPLICED = 43, JS_INTRINSIC_ARRAY_SPLICE = 44,
       JS_INTRINSIC_ARRAY_FLAT = 45, JS_INTRINSIC_ARRAY_TO_SORTED = 46,
       JS_INTRINSIC_ARRAY_SORT = 47, JS_INTRINSIC_STRING_SUBSTR = 48,
       JS_INTRINSIC_ARRAY_FOR_EACH = 49, JS_INTRINSIC_ARRAY_MAP = 50,
       JS_INTRINSIC_ARRAY_FILTER = 51, JS_INTRINSIC_ARRAY_SOME = 52,
       JS_INTRINSIC_ARRAY_EVERY = 53, JS_INTRINSIC_ARRAY_FIND = 54,
       JS_INTRINSIC_ARRAY_FIND_INDEX = 55, JS_INTRINSIC_ARRAY_FIND_LAST = 56,
       JS_INTRINSIC_ARRAY_FIND_LAST_INDEX = 57, JS_INTRINSIC_ARRAY_REDUCE = 58,
       JS_INTRINSIC_ARRAY_REDUCE_RIGHT = 59, JS_INTRINSIC_ARRAY_FLAT_MAP = 60,
       JS_INTRINSIC_NODELIST_FOR_EACH = 61 };

typedef struct program program;
typedef struct js_host {
    bool (*global)(program *p, const instruction *key, bool write, js_value *value, bool *found);
    void *context;
    bool (*attach)(program *p, void *owner);
    void (*detach)(void *context);
    bool (*valid)(const void *context);
    bool (*can_eval)(const void *context);
    void (*running)(program *p, bool active);
    sb_script_status (*flush)(program *p);
    bool (*read)(program *p, const instruction *key, size_t id, js_value base,
                 void *payload, js_value *out);
    bool (*read_key)(program *p, size_t offset, size_t id, const js_string *key,
                     js_value *out, bool *handled);
    bool (*read_index)(program *p, size_t offset, size_t id, js_value base, uint32_t index, js_value *out);
    bool (*indexed_length)(program *p, js_value base, size_t offset, uint32_t *out);
    bool (*iterable_length)(program *p, js_value base, size_t offset, uint32_t *out);
    bool (*node_list)(js_value base);
    bool (*write)(program *p, const instruction *key, size_t id, js_value value);
    bool (*write_key)(program *p, size_t offset, size_t id, const js_string *key,
                      js_value value, bool *handled);
    bool (*call)(program *p, js_value callee, const js_value *args, size_t argc,
                 size_t offset, js_value *out);
} js_host;

struct program {
    js_state s;
    js_host host;
    js_token current;
    instruction *code;
    size_t capacity, count, tokens, height, stack_size;
    size_t *buckets;
    binding *bindings;
    size_t slots, used, scope;
    loop_context loop;
    routine *functions, *compiling;
    size_t function_count, last_instance, live_bytes;
    frame root, *active;
    struct js_object *objects;
    js_value host_root; /* Shared argument across callbacks in one host task. */
    size_t payloads_since_gc; /* Limit the cost of scanning discarded host events. */
};

sb_script_status js_realm_create(const char *source, size_t length,
                                 const sb_script_options *options, const js_host *host,
                                 void *owner, sb_script_realm **out, sb_script_result *result);
sb_script_status js_realm_flush(sb_script_realm *realm);
sb_script_status js_realm_enter(sb_script_realm *realm, void (*task)(program *, void *),
                                void *context, js_exception *reported, sb_script_result *result);
bool js_host_object(program *p, size_t host_id, size_t offset, js_value *out);
size_t js_host_id(js_value value);
/* Host payloads contain only native data and no pointers to GC objects. */
void *js_new_host_payload(program *p, size_t bytes, size_t offset, js_value *out);
void *js_host_payload(js_value base);
js_string *js_create_string(program *p, size_t length, size_t offset);
bool js_step(js_state *s, size_t at);
void *js_reserve(program *p, size_t count, size_t stride, size_t offset);
bool js_matches(const program *p, size_t offset, size_t length, const char *name);
bool js_builtin(const program *p, size_t offset, size_t length, js_value *value);
bool js_lookup(program *p, size_t offset, size_t length, size_t scope,
               bool parents, size_t *bucket, size_t *found);
/* Allocations can trigger collection. Hold object values in frame stacks,
 * completions, initialized bindings or reachable fields across js_reserve. */
bool js_collect(program *p, size_t offset);
void js_free_objects(program *p);
bool js_new_object(program *p, size_t offset, js_value *out);
bool js_new_array(program *p, size_t offset, js_value *out);
bool js_is_array(js_value value);
bool js_is_plain_object(js_value value);
bool js_array_like_length(program *p, js_value object, size_t offset, uint32_t *out);
uint32_t js_array_length(js_value value);
bool js_array_own_index(program *p, js_value array, uint32_t index, size_t offset,
                        bool *present, js_value *out);
bool js_iteration_next(program *p, js_value source, uint32_t *index, size_t offset, bool *has, js_value *out);
bool js_array_from(program *p, const js_value *args, size_t argc, size_t offset, js_value *out);
bool js_array_method(program *p, js_value callee, const js_value *args, size_t argc, size_t offset, js_value *out);
bool js_string_method(program *p, js_value callee, const js_value *args, size_t argc, size_t offset, js_value *out);
bool js_array_literal_length(program *p, js_value value, size_t length, size_t offset);
bool js_error_object(program *p, sb_script_status status, const char *message,
                     size_t offset, js_value *out);
bool js_unary(program *p, const instruction *code, js_value operand, js_value *out);
bool js_ascii_string(program *p, const char *text, size_t offset, js_value *out);
bool js_property_key(program *p, js_value value, size_t offset, js_value *out);
bool js_is_prototype_key(const js_string *key);
bool js_normalize_computed_key(program *p, size_t offset, js_value key, js_value *out);
bool js_read_computed(program *p, size_t offset, js_value base, js_value key, bool bind_method, js_value *out);
bool js_write_computed(program *p, size_t offset, js_value base, js_value key, js_value value);
bool js_read_property(program *p, const instruction *key, js_value base, js_value *out);
bool js_write_property(program *p, const instruction *key, js_value base, js_value value);
/* Strings have one reference per live owner, including object properties.
 * A move transfers ownership. A copy needs js_retain. */
js_value js_retain(js_value value);
void js_release(program *p, js_value value);
bool js_string_literal(program *p, js_token token, js_value *out);
bool js_ecma_whitespace(uint16_t c);
bool js_string_number(program *p, const js_string *s, size_t offset, double *out);
bool js_string_binary(program *p, js_token_kind op, js_value a, js_value b,
                      size_t offset, js_value *out);
bool js_publish(program *p, js_value value);
bool js_compile(program *p);
void js_execute(program *p);
void js_call(program *p, js_value function, size_t offset);
void js_invoke_callback(program *p, size_t function, size_t offset, const js_value *argument);

#endif
