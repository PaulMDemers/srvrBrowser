#include "program.h"
#include <math.h>
#include <stdlib.h>

/* Iteration state is allocated only for an active intrinsic continuation;
 * ordinary call frames retain their existing memory footprint. SIZE_MAX is
 * outside the range of executable program counters. */
typedef struct {
    frame base;
    uint32_t index, length, output_index;
    size_t offset;
    unsigned method;
    bool waiting_callback, have_accumulator, from_indexed, from_array_like;
} iteration_frame;

bool js_raise(js_state *s, sb_script_status status, size_t offset, const char *message) {
    s->pending = (js_exception){.status = status, .offset = offset, .message = message};
    return false;
}

/* Cached name resolution identifies a declaration. Only the active frame
 * determines where a local lives, including during recursive calls. */
static cell *storage(program *p, binding *b) {
    return b->local ? &p->active->locals[b->local - 1] : &b->global;
}

static bool access_name(program *p, instruction *code, js_value *value) {
    reference *name = &code->name;
    bool write = code->op == STORE_NAME;
    /* The location is fixed for this instruction. Initialization and
     * value change on each block entry, so never cache either of them. */
    size_t bucket;
    if (!name->cached && !js_lookup(p, code->offset, name->length, name->scope,
                                    true, &bucket, &name->cached)) return false;
    if (!name->cached) {
        if (p->host.global) {
            bool found = false;
            if (!p->host.global(p, code, write, value, &found)) return false;
            if (found) return true;
        }
        js_value constant;
        if (!js_builtin(p, code->offset, name->length, &constant)) {
            if (code->token != JS_TYPEOF)
                return js_raise(&p->s, SB_SCRIPT_REFERENCE, code->offset, "unknown identifier");
            /* A later script may declare this name. Leave the cache empty. */
            constant = (js_value){.kind = SB_SCRIPT_UNDEFINED};
        }
        if (write) return js_raise(&p->s, SB_SCRIPT_TYPE, code->offset, "read-only global");
        *value = constant;
        return true;
    }
    binding *b = &p->bindings[name->cached - 1];
    cell *location = storage(p, b);
    if (!location->initialized)
        return js_raise(&p->s, SB_SCRIPT_REFERENCE, code->offset, "uninitialized binding");
    else if (!write) *value = js_retain(location->value);
    else if (b->immutable)
        return js_raise(&p->s, SB_SCRIPT_TYPE, code->offset, "assignment to constant");
    else {
        js_release(p, location->value);
        location->value = js_retain(*value);
    }
    return true;
}

/* Link before allocating locals so partially constructed calls follow the
 * same teardown path on cancellation, allocation failure and normal return. */
static bool invoke(program *p, const instruction *code) {
    frame *caller = p->active;
    size_t base = caller->top - code->argc - 1;
    js_value callee = caller->stack[base];
    if (callee.kind != SB_SCRIPT_FUNCTION)
        return js_raise(&p->s, SB_SCRIPT_TYPE, code->offset, "value is not callable");
    if (caller->depth >= p->s.limits.call_depth)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, code->offset, "call depth exceeded");

    if (callee.function == JS_INTRINSIC_FUNCTION) {
        js_value result;
        bool from_map = callee.method == JS_INTRINSIC_ARRAY_FROM && code->argc > 1 &&
                        caller->stack[base + 2].kind != SB_SCRIPT_UNDEFINED;
        bool node_list = callee.method == JS_INTRINSIC_NODELIST_FOR_EACH;
        if (from_map || node_list || callee.method == JS_INTRINSIC_ARRAY_FOR_EACH || callee.method == JS_INTRINSIC_ARRAY_MAP ||
            callee.method == JS_INTRINSIC_ARRAY_FILTER || callee.method == JS_INTRINSIC_ARRAY_SOME ||
            callee.method == JS_INTRINSIC_ARRAY_EVERY || callee.method == JS_INTRINSIC_ARRAY_FIND ||
            callee.method == JS_INTRINSIC_ARRAY_FIND_INDEX || callee.method == JS_INTRINSIC_ARRAY_FIND_LAST ||
            callee.method == JS_INTRINSIC_ARRAY_FIND_LAST_INDEX || callee.method == JS_INTRINSIC_ARRAY_REDUCE ||
            callee.method == JS_INTRINSIC_ARRAY_REDUCE_RIGHT || callee.method == JS_INTRINSIC_ARRAY_FLAT_MAP) {
            bool reduce = callee.method == JS_INTRINSIC_ARRAY_REDUCE || callee.method == JS_INTRINSIC_ARRAY_REDUCE_RIGHT;
            js_value array = from_map ? caller->stack[base + 1] :
                (js_value){.kind = SB_SCRIPT_OBJECT, .object = callee.object};
            if (!from_map && !node_list && (!callee.object_receiver || !js_is_array(array)))
                return js_raise(&p->s, SB_SCRIPT_TYPE, code->offset, "invalid array receiver");
            if (node_list && (!callee.object_receiver || !p->host.node_list ||
                              !p->host.node_list(array) || !p->host.indexed_length || !p->host.read_index))
                return js_raise(&p->s, SB_SCRIPT_TYPE, code->offset, "invalid NodeList receiver");
            size_t callback = base + (from_map ? 2 : 1);
            if ((!from_map && !code->argc) || caller->stack[callback].kind != SB_SCRIPT_FUNCTION)
                return js_raise(&p->s, SB_SCRIPT_TYPE, code->offset, "callback is not callable");
            size_t this_argument = from_map ? 3 : 2;
            if (!reduce && code->argc >= this_argument && caller->stack[base + this_argument].kind != SB_SCRIPT_UNDEFINED)
                return js_raise(&p->s, SB_SCRIPT_TYPE, code->offset, "unsupported callback thisArg");
            bool from_indexed = false, from_array_like = false;
            uint32_t source_length = 0;
            if (node_list && !p->host.indexed_length(p, array, code->offset, &source_length)) return false;
            if (from_map && !js_is_array(array) && array.kind != SB_SCRIPT_STRING) {
                if (js_is_plain_object(array)) {
                    from_array_like = true;
                    if (!js_array_like_length(p, array, code->offset, &source_length)) return false;
                } else if (array.kind == SB_SCRIPT_NUMBER || array.kind == SB_SCRIPT_BOOLEAN) {
                    /* Boxed numbers and booleans have no length or indexed properties. */
                    from_array_like = true;
                } else {
                    size_t id = js_host_id(array);
                    if (!id || !p->host.indexed_length || !p->host.read_index)
                        return js_raise(&p->s, SB_SCRIPT_TYPE, code->offset, "unsupported Array.from source");
                    if (!p->host.iterable_length) {
                        from_indexed = true;
                        if (!p->host.indexed_length(p, array, code->offset, &source_length)) return false;
                    }
                }
            }
            /* A tagged frame is both a GC root and a continuation; callbacks
             * run in the main VM loop and unwind through ordinary frames. */
            iteration_frame *iteration = js_reserve(p, 1, sizeof(*iteration), code->offset);
            if (!iteration) return false;
            frame *f = &iteration->base;
            *f = (frame){.caller = caller, .depth = caller->depth + 1,
                         .frame_bytes = sizeof(*iteration), .pc = SIZE_MAX};
            iteration->method = callee.method;
            iteration->from_indexed = from_indexed;
            iteration->from_array_like = from_array_like;
            iteration->length = (from_map || node_list) ? source_length : js_array_length(array);
            if (callee.method == JS_INTRINSIC_ARRAY_FIND_LAST || callee.method == JS_INTRINSIC_ARRAY_FIND_LAST_INDEX ||
                callee.method == JS_INTRINSIC_ARRAY_REDUCE_RIGHT)
                iteration->index = iteration->length;
            iteration->offset = code->offset;
            p->active = f;
            size_t slots = reduce ? 9 : 8;
            f->stack = js_reserve(p, slots, sizeof(*f->stack), code->offset);
            if (!f->stack) return false;
            f->frame_bytes += slots * sizeof(*f->stack);
            f->stack[0] = js_retain(array);
            f->stack[1] = js_retain(caller->stack[callback]);
            f->top = 2;
            if (iteration->method == JS_INTRINSIC_ARRAY_MAP || iteration->method == JS_INTRINSIC_ARRAY_FILTER ||
                iteration->method == JS_INTRINSIC_ARRAY_FLAT_MAP || from_map) {
                if (!js_new_array(p, code->offset, &f->stack[2])) return false;
                f->top = 3;
                if (iteration->method == JS_INTRINSIC_ARRAY_MAP &&
                    !js_array_literal_length(p, f->stack[2], iteration->length, code->offset)) return false;
            } else {
                if (reduce && code->argc > 1) {
                    f->stack[2] = js_retain(caller->stack[base + 2]);
                    iteration->have_accumulator = true;
                } else if (iteration->method == JS_INTRINSIC_ARRAY_SOME || iteration->method == JS_INTRINSIC_ARRAY_EVERY)
                    f->stack[2] = (js_value){.kind = SB_SCRIPT_BOOLEAN,
                                             .number = iteration->method == JS_INTRINSIC_ARRAY_EVERY};
                else if (iteration->method == JS_INTRINSIC_ARRAY_FIND_INDEX ||
                         iteration->method == JS_INTRINSIC_ARRAY_FIND_LAST_INDEX)
                    f->stack[2] = (js_value){.kind = SB_SCRIPT_NUMBER, .number = -1};
                else f->stack[2] = (js_value){.kind = SB_SCRIPT_UNDEFINED};
                f->top = 3;
            }
            f->stack[3] = (js_value){.kind = SB_SCRIPT_UNDEFINED};
            f->top = 4;
            while (caller->top > base) js_release(p, caller->stack[--caller->top]);
            return true;
        }
        if (callee.method == JS_INTRINSIC_ARRAY) {
            bool length_only = code->argc == 1 && caller->stack[base + 1].kind == SB_SCRIPT_NUMBER;
            double length = length_only ? caller->stack[base + 1].number : 0;
            if (length_only && (!isfinite(length) || length < 0 || length > UINT32_MAX || trunc(length) != length))
                return js_raise(&p->s, SB_SCRIPT_TYPE, code->offset, "invalid array length");
            /* Put the new object on the active operand stack before any
             * further allocations can trigger collection. */
            if (!js_new_array(p, code->offset, &caller->stack[base])) return false;
            js_value array = caller->stack[base];
            if (length_only) {
                if (!js_array_literal_length(p, array, (uint32_t)length, code->offset)) return false;
            } else {
                for (size_t i = 0; i < code->argc; ++i) {
                    if (i >= UINT32_MAX) return js_fail(&p->s, SB_SCRIPT_LIMIT, code->offset, "too many array elements");
                    if (!js_step(&p->s, code->offset)) return false;
                    js_value key = {.kind = SB_SCRIPT_NUMBER, .number = (double)i};
                    if (!js_write_computed(p, code->offset, array, key, caller->stack[base + 1 + i])) return false;
                }
            }
            while (caller->top > base + 1) js_release(p, caller->stack[--caller->top]);
            return true;
        }
        if (callee.method == JS_INTRINSIC_ARRAY_FROM) {
            if (!js_array_from(p, caller->stack + base + 1, code->argc, code->offset, &result)) return false;
        } else if (callee.method == JS_INTRINSIC_IS_ARRAY) {
            bool array = code->argc && js_is_array(caller->stack[base + 1]);
            result = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = array};
        } else if ((callee.method >= JS_INTRINSIC_STRING_AT && callee.method <= JS_INTRINSIC_STRING_CONCAT) ||
                   callee.method == JS_INTRINSIC_STRING_REPEAT || callee.method == JS_INTRINSIC_STRING_IS_WELL_FORMED ||
                   callee.method == JS_INTRINSIC_STRING_TO_WELL_FORMED || callee.method == JS_INTRINSIC_STRING_SUBSTR) {
            if (!js_string_method(p, callee, caller->stack + base + 1, code->argc, code->offset, &result)) return false;
        } else if (callee.method == JS_INTRINSIC_ARRAY_PUSH || callee.method == JS_INTRINSIC_ARRAY_POP ||
                   callee.method == JS_INTRINSIC_ARRAY_INCLUDES || callee.method == JS_INTRINSIC_ARRAY_INDEX_OF ||
                   callee.method == JS_INTRINSIC_ARRAY_SLICE || callee.method == JS_INTRINSIC_ARRAY_JOIN ||
                   callee.method == JS_INTRINSIC_ARRAY_AT || callee.method == JS_INTRINSIC_ARRAY_REVERSE ||
                   callee.method == JS_INTRINSIC_ARRAY_CONCAT || callee.method == JS_INTRINSIC_ARRAY_FILL ||
                   callee.method == JS_INTRINSIC_ARRAY_LAST_INDEX_OF || callee.method == JS_INTRINSIC_ARRAY_TO_REVERSED ||
                   callee.method == JS_INTRINSIC_ARRAY_WITH || callee.method == JS_INTRINSIC_ARRAY_COPY_WITHIN ||
                   callee.method == JS_INTRINSIC_ARRAY_SHIFT || callee.method == JS_INTRINSIC_ARRAY_UNSHIFT ||
                   callee.method == JS_INTRINSIC_ARRAY_TO_SPLICED || callee.method == JS_INTRINSIC_ARRAY_SPLICE ||
                   callee.method == JS_INTRINSIC_ARRAY_FLAT || callee.method == JS_INTRINSIC_ARRAY_TO_SORTED ||
                   callee.method == JS_INTRINSIC_ARRAY_SORT) {
            if (!js_array_method(p, callee, caller->stack + base + 1, code->argc, code->offset, &result)) return false;
        } else return js_raise(&p->s, SB_SCRIPT_TYPE, code->offset, "unsupported intrinsic call");
        while (caller->top > base) js_release(p, caller->stack[--caller->top]);
        caller->stack[caller->top++] = result;
        return true;
    }
    if (callee.function == SIZE_MAX) {
        if (!p->host.call || (callee.object_receiver ? !callee.object : !callee.receiver))
            return js_raise(&p->s, SB_SCRIPT_TYPE, code->offset, "invalid method receiver");
        js_value result;
        if (!p->host.call(p, callee, caller->stack + base + 1, code->argc, code->offset, &result))
            return false;
        while (caller->top > base) js_release(p, caller->stack[--caller->top]);
        caller->stack[caller->top++] = result;
        return true;
    }

    const routine *fn = &p->functions[callee.function];
    frame *f = js_reserve(p, 1, sizeof(frame), code->offset);
    if (!f) return false;
    *f = (frame){.caller = caller, .pc = fn->start, .scope = fn->start,
                 .depth = caller->depth + 1,
                 .frame_bytes = sizeof(frame)};
    p->active = f;
    if (fn->locals) {
        f->locals = js_reserve(p, fn->locals, sizeof(cell), code->offset);
        if (!f->locals) return false;
        f->local_count = fn->locals;
        f->frame_bytes += fn->locals * sizeof(cell);
    }
    if (fn->stack_size) {
        f->stack = js_reserve(p, fn->stack_size, sizeof(js_value), code->offset);
        if (!f->stack) return false;
        f->frame_bytes += fn->stack_size * sizeof(js_value);
    }
    /* Parameters occupy the first local slots. Missing arguments start
     * as undefined. Other locals stay uninitialized until their declaration. */
    for (size_t i = 0; i < fn->locals; ++i) {
        if (!js_step(&p->s, code->offset)) return false;
        if (i < fn->parameters) {
            f->locals[i].initialized = true;
            if (i < code->argc) f->locals[i].value = js_retain(caller->stack[base + 1 + i]);
        }
    }
    while (caller->top > base) js_release(p, caller->stack[--caller->top]);
    return true;
}

static void clear_values(program *p, frame *f) {
    while (f->top) js_release(p, f->stack[--f->top]);
    for (size_t i = 0; i < f->local_count; ++i)
        if (f->locals[i].initialized) js_release(p, f->locals[i].value);
    js_release(p, f->completion);
}

static void pop_frame(program *p) {
    frame *f = p->active;
    p->active = f->caller;
    clear_values(p, f);
    /* Only the frame's own allocations are released here. A returned
     * string or global assignment can keep a callee allocation alive. */
    p->live_bytes -= f->frame_bytes;
    free(f->stack);
    free(f->locals);
    free(f);
}

/* Cells start uninitialized. Release their contents on every way out of
 * the block so a later iteration can reuse them without retaining text. */
static bool leave_scopes(program *p, size_t scope, size_t until) {
    while (scope != until) {
        const instruction *entry = &p->code[scope - 1];
        if (!js_step(&p->s, entry->offset)) return false;
        for (size_t i = entry->block.first; i; i = p->bindings[i - 1].sibling) {
            binding *b = &p->bindings[i - 1];
            if (!js_step(&p->s, b->offset)) return false;
            cell *location = storage(p, b);
            if (location->initialized) js_release(p, location->value);
            location->initialized = false;
        }
        scope = entry->block.parent;
    }
    return true;
}

/* A try statement starts at an empty operand stack. Drop any incomplete
 * expression in the receiving frame, including operands awaiting a call.
 * The thrown value owns its reference while frames are unwound. No heap
 * allocation can occur between popping it and rooting it in the handler. */
static bool dispatch_throw(program *p, js_value thrown, js_exception reason) {
    size_t offset = reason.offset;
    for (;;) {
        frame *f = p->active;
        for (size_t scope = f->scope; scope; ) {
            if (!js_step(&p->s, offset)) return false;
            const instruction *entry = &p->code[scope - 1];
            if (entry->block.handler) {
                if (!leave_scopes(p, f->scope, entry->block.parent)) return false;
                while (f->top) js_release(p, f->stack[--f->top]);
                js_release(p, f->completion);
                f->completion = (js_value){.kind = SB_SCRIPT_UNDEFINED};
                f->scope = entry->block.parent;
                f->pc = entry->block.handler;
                /* Construct a runtime error only when caught. Root its slot
                 * before allocating either string or field so collection can
                 * run even while the object is partially initialized. */
                f->stack[f->top++] = thrown;
                if (reason.status == SB_SCRIPT_UNCAUGHT) return true;
                return js_error_object(p, reason.status, reason.message, offset, &f->stack[0]);
            }
            scope = entry->block.parent;
        }
        if (!f->caller) {
            p->s.uncaught = true;
            return js_fail(&p->s, reason.status, offset, reason.message);
        }
        if (!js_step(&p->s, offset)) return false;
        pop_frame(p);
    }
}

static bool needs_conversion(js_value value) {
    return value.kind == SB_SCRIPT_FUNCTION || value.kind == SB_SCRIPT_OBJECT;
}

/* The mapped value and destination stay rooted in the continuation. There are
 * no accessors or callbacks while copying one actual array, so its elements
 * remain reachable from that mapped value across allocating writes. */
static bool flat_map_append(program *p, iteration_frame *iteration, js_value value, size_t offset) {
    frame *f = &iteration->base;
    bool array = js_is_array(value);
    uint32_t length = array ? js_array_length(value) : 1;
    for (uint32_t i = 0; i < length; ++i) {
        if (!js_step(&p->s, offset)) return false;
        bool present = true;
        js_value item = value;
        if (array && !js_array_own_index(p, value, i, offset, &present, &item)) return false;
        if (!present) continue;
        if (iteration->output_index == UINT32_MAX) {
            if (array) js_release(p, item);
            return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "flattened array too large");
        }
        js_value key = {.kind = SB_SCRIPT_NUMBER, .number = iteration->output_index};
        bool ok = js_write_computed(p, offset, f->stack[2], key, item);
        if (array) js_release(p, item);
        if (!ok) return false;
        ++iteration->output_index;
    }
    return true;
}

static bool execute(program *p) {
    while (p->active->pc == SIZE_MAX || p->active->pc < p->count) {
        frame *f = p->active;
        if (f->pc == SIZE_MAX) {
            iteration_frame *iteration = (iteration_frame *)f;
            size_t offset = iteration->offset;
            bool reverse = iteration->method == JS_INTRINSIC_ARRAY_FIND_LAST ||
                           iteration->method == JS_INTRINSIC_ARRAY_FIND_LAST_INDEX ||
                           iteration->method == JS_INTRINSIC_ARRAY_REDUCE_RIGHT;
            bool reduce = iteration->method == JS_INTRINSIC_ARRAY_REDUCE ||
                          iteration->method == JS_INTRINSIC_ARRAY_REDUCE_RIGHT;
            bool from_map = iteration->method == JS_INTRINSIC_ARRAY_FROM;
            if (!js_step(&p->s, offset)) return false;
            if (iteration->waiting_callback) {
                if (reduce) {
                    js_release(p, f->stack[2]);
                    f->stack[2] = f->stack[--f->top];
                    f->stack[f->top] = (js_value){.kind = SB_SCRIPT_UNDEFINED};
                    iteration->waiting_callback = false;
                    continue;
                }
                bool truth = js_truthy(f->stack[f->top - 1]);
                if (truth && (iteration->method == JS_INTRINSIC_ARRAY_FIND ||
                              iteration->method == JS_INTRINSIC_ARRAY_FIND_INDEX ||
                              iteration->method == JS_INTRINSIC_ARRAY_FIND_LAST ||
                              iteration->method == JS_INTRINSIC_ARRAY_FIND_LAST_INDEX)) {
                    js_value result = (iteration->method == JS_INTRINSIC_ARRAY_FIND ||
                                       iteration->method == JS_INTRINSIC_ARRAY_FIND_LAST) ?
                        js_retain(f->stack[3]) :
                        (js_value){.kind = SB_SCRIPT_NUMBER,
                                   .number = reverse ? iteration->index : iteration->index - 1};
                    pop_frame(p);
                    p->active->stack[p->active->top++] = result;
                    continue;
                }
                if ((iteration->method == JS_INTRINSIC_ARRAY_SOME && truth) ||
                    (iteration->method == JS_INTRINSIC_ARRAY_EVERY && !truth)) {
                    js_value result = {.kind = SB_SCRIPT_BOOLEAN, .number = truth};
                    pop_frame(p);
                    p->active->stack[p->active->top++] = result;
                    continue;
                }
                if (iteration->method == JS_INTRINSIC_ARRAY_MAP || from_map) {
                    js_value key = {.kind = SB_SCRIPT_NUMBER, .number = iteration->index - 1};
                    if (!js_write_computed(p, offset, f->stack[2], key, f->stack[f->top - 1])) return false;
                } else if (iteration->method == JS_INTRINSIC_ARRAY_FLAT_MAP) {
                    if (!flat_map_append(p, iteration, f->stack[f->top - 1], offset)) return false;
                } else if (iteration->method == JS_INTRINSIC_ARRAY_FILTER && truth) {
                    js_value key = {.kind = SB_SCRIPT_NUMBER, .number = iteration->output_index};
                    if (!js_write_computed(p, offset, f->stack[2], key, f->stack[3])) return false;
                    ++iteration->output_index;
                }
                js_release(p, f->stack[--f->top]);
                js_release(p, f->stack[3]);
                f->stack[3] = (js_value){.kind = SB_SCRIPT_UNDEFINED};
                iteration->waiting_callback = false;
            }
            if (!from_map && (reverse ? iteration->index == 0 : iteration->index == iteration->length)) {
                if (reduce && !iteration->have_accumulator)
                    return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "reduce of empty array with no initial value");
                js_value result = js_retain(f->stack[2]);
                pop_frame(p);
                p->active->stack[p->active->top++] = result;
                continue;
            }
            uint32_t index;
            bool present = false;
            js_value value = {0};
            if (from_map) {
                /* The source cursor counts UTF-16 units for strings; the
                 * separately maintained callback index counts code points. */
                if (iteration->from_array_like) {
                    present = iteration->output_index < iteration->length;
                    js_value key = {.kind = SB_SCRIPT_NUMBER, .number = iteration->output_index};
                    if (present && !js_read_computed(p, offset, f->stack[0], key, false, &value)) return false;
                    if (present) ++iteration->output_index;
                } else if (iteration->from_indexed) {
                    present = iteration->output_index < iteration->length;
                    if (present && !p->host.read_index(p, offset, js_host_id(f->stack[0]), f->stack[0],
                                                       iteration->output_index++, &value)) return false;
                } else if (!js_iteration_next(p, f->stack[0], &iteration->output_index, offset, &present, &value)) {
                    return false;
                }
                if (!present) {
                    js_value result = js_retain(f->stack[2]);
                    pop_frame(p);
                    p->active->stack[p->active->top++] = result;
                    continue;
                }
                if (iteration->index == UINT32_MAX) {
                    js_release(p, value);
                    return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "mapped array too large");
                }
                index = iteration->index++;
            } else {
                index = reverse ? --iteration->index : iteration->index++;
                if (iteration->method == JS_INTRINSIC_NODELIST_FOR_EACH) {
                    if (!p->host.read_index(p, offset, js_host_id(f->stack[0]), f->stack[0], index, &value)) return false;
                    /* A live NodeList may shrink below its captured length. */
                    present = value.kind != SB_SCRIPT_UNDEFINED;
                } else if (!js_array_own_index(p, f->stack[0], index, offset, &present, &value)) return false;
            }
            if (!present && iteration->method != JS_INTRINSIC_ARRAY_FIND &&
                iteration->method != JS_INTRINSIC_ARRAY_FIND_INDEX &&
                iteration->method != JS_INTRINSIC_ARRAY_FIND_LAST &&
                iteration->method != JS_INTRINSIC_ARRAY_FIND_LAST_INDEX) continue;
            if (reduce && !iteration->have_accumulator) {
                f->stack[2] = value;
                iteration->have_accumulator = true;
                continue;
            }
            /* Slot 3 holds filter/find's original value across the callback;
             * slots 4-7 form the ordinary callback call and its arguments. */
            if (iteration->method == JS_INTRINSIC_ARRAY_FILTER || iteration->method == JS_INTRINSIC_ARRAY_FIND ||
                iteration->method == JS_INTRINSIC_ARRAY_FIND_LAST)
                f->stack[3] = js_retain(value);
            f->stack[4] = js_retain(f->stack[1]);
            if (reduce) {
                f->stack[5] = js_retain(f->stack[2]);
                f->stack[6] = value;
                f->stack[7] = (js_value){.kind = SB_SCRIPT_NUMBER, .number = index};
                f->stack[8] = js_retain(f->stack[0]);
                f->top = 9;
            } else if (from_map) {
                f->stack[5] = value;
                f->stack[6] = (js_value){.kind = SB_SCRIPT_NUMBER, .number = index};
                f->top = 7;
            } else {
                f->stack[5] = value;
                f->stack[6] = (js_value){.kind = SB_SCRIPT_NUMBER, .number = index};
                f->stack[7] = js_retain(f->stack[0]);
                f->top = 8;
            }
            iteration->waiting_callback = true;
            instruction call = {.op = CALL, .offset = offset, .argc = reduce ? 4 : from_map ? 2 : 3};
            if (!invoke(p, &call)) return false;
            continue;
        }
        js_value *stack = f->stack;
        instruction *code = &p->code[f->pc++];
        if (!js_step(&p->s, code->offset)) return false;
        switch (code->op) {
            case PUSH: stack[f->top++] = js_retain(code->literal); break;
            case READ_NAME:
                if (!access_name(p, code, &stack[f->top])) return false;
                ++f->top;
                break;
            case STORE_NAME:
                if (!access_name(p, code, &stack[f->top - 1])) return false;
                break;
            case UPDATE_NAME: case UPDATE_PROPERTY: case UPDATE_COMPUTED: {
                js_value old, numeric;
                bool property = code->op == UPDATE_PROPERTY;
                bool computed = code->op == UPDATE_COMPUTED;
                instruction access = *code;
                access.op = READ_NAME;
                if (property) {
                    if (!js_read_property(p, code, stack[f->top - 1], &old)) return false;
                } else if (computed) {
                    if (!js_read_computed(p, code->offset, stack[f->top - 2], stack[f->top - 1], false, &old))
                        return false;
                } else if (!access_name(p, &access, &old)) return false;
                instruction conversion = {.token = JS_PLUS, .offset = code->offset};
                if (!js_unary(p, &conversion, old, &numeric)) {
                    js_release(p, old);
                    return false;
                }
                js_release(p, old);
                js_value updated = numeric;
                updated.number += (code->token == JS_INCREMENT || code->token == JS_PRE_INCREMENT) ? 1.0 : -1.0;
                if (computed) {
                    if (!js_write_computed(p, code->offset, stack[f->top - 2], stack[f->top - 1], updated))
                        return false;
                    js_release(p, stack[f->top - 2]);
                    js_release(p, stack[f->top - 1]);
                    stack[f->top - 2] = (code->token == JS_PRE_INCREMENT || code->token == JS_PRE_DECREMENT) ? updated : numeric;
                    --f->top;
                } else if (property) {
                    if (!js_write_property(p, code, stack[f->top - 1], updated)) return false;
                    js_release(p, stack[f->top - 1]);
                    stack[f->top - 1] = (code->token == JS_PRE_INCREMENT || code->token == JS_PRE_DECREMENT) ? updated : numeric;
                } else {
                    access.op = STORE_NAME;
                    if (!access_name(p, &access, &updated)) return false;
                    stack[f->top++] = (code->token == JS_PRE_INCREMENT || code->token == JS_PRE_DECREMENT) ? updated : numeric;
                }
                break;
            }
            case INITIALIZE: {
                cell *location = storage(p, &p->bindings[code->slot]);
                location->value = stack[--f->top];
                location->initialized = true;
                break;
            }
            case NEW_FUNCTION:
                if (p->last_instance == SIZE_MAX)
                    return js_fail(&p->s, SB_SCRIPT_LIMIT, code->offset, "function identity exhausted");
                stack[f->top++] = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = code->slot,
                                              .instance = ++p->last_instance};
                break;
            case NEW_OBJECT:
                if (!js_new_object(p, code->offset, &stack[f->top])) return false;
                ++f->top;
                break;
            case NEW_ARRAY:
                if (!js_new_array(p, code->offset, &stack[f->top])) return false;
                ++f->top;
                break;
            case ARRAY_LITERAL_LENGTH:
                if (!js_array_literal_length(p, stack[f->top - 1], code->slot, code->offset)) return false;
                break;
            case NORMALIZE_COMPUTED_KEY: {
                js_value key;
                if (!js_normalize_computed_key(p, code->offset, stack[f->top - 1], &key)) return false;
                js_release(p, stack[f->top - 1]);
                stack[f->top - 1] = key;
                break;
            }
            case DEFINE_COMPUTED: {
                if (!js_write_computed(p, code->offset, stack[f->top - 3], stack[f->top - 2],
                                       stack[f->top - 1])) return false;
                js_release(p, stack[f->top - 2]);
                js_release(p, stack[f->top - 1]);
                f->top -= 2;
                break;
            }
            case READ_COMPUTED_KEEP:
                if (!js_read_computed(p, code->offset, stack[f->top - 2], stack[f->top - 1], false, &stack[f->top]))
                    return false;
                ++f->top;
                break;
            case READ_COMPUTED: {
                js_value result;
                if (!js_read_computed(p, code->offset, stack[f->top - 2], stack[f->top - 1], code->token == JS_LPAREN, &result))
                    return false;
                js_release(p, stack[f->top - 2]);
                js_release(p, stack[f->top - 1]);
                stack[f->top - 2] = result;
                --f->top;
                break;
            }
            case STORE_COMPUTED: {
                js_value value = stack[f->top - 1];
                if (!js_write_computed(p, code->offset, stack[f->top - 3], stack[f->top - 2], value))
                    return false;
                js_release(p, stack[f->top - 3]);
                js_release(p, stack[f->top - 2]);
                stack[f->top - 3] = value;
                f->top -= 2;
                break;
            }
            case READ_PROPERTY: {
                js_value base = stack[f->top - 1];
                if (!js_read_property(p, code, base, &stack[f->top - 1])) return false;
                js_release(p, base);
                break;
            }
            case READ_PROPERTY_KEEP:
                if (!js_read_property(p, code, stack[f->top - 1], &stack[f->top])) return false;
                ++f->top;
                break;
            case DEFINE_PROPERTY: case STORE_PROPERTY: {
                js_value base = stack[f->top - 2], value = stack[f->top - 1];
                if (!js_write_property(p, code, base, value)) return false;
                if (code->op == DEFINE_PROPERTY) js_release(p, value);
                else {
                    js_release(p, base);
                    stack[f->top - 2] = value;
                }
                --f->top;
                break;
            }
            case UNARY: {
                js_value result;
                if (!js_unary(p, code, stack[f->top - 1], &result)) return false;
                js_release(p, stack[f->top - 1]);
                stack[f->top - 1] = result;
                break;
            }
            case BINARY: {
                js_value left = stack[f->top - 2], right = stack[f->top - 1], result;
                if ((needs_conversion(left) || needs_conversion(right)) &&
                    code->token != JS_EQ && code->token != JS_NE)
                    return js_fail(&p->s, SB_SCRIPT_TYPE, code->offset, "unsupported object conversion");
                if (left.kind == SB_SCRIPT_STRING || right.kind == SB_SCRIPT_STRING) {
                    if (!js_string_binary(p, code->token, left, right, code->offset, &result))
                        return false;
                } else result = js_binary(code->token, left, right);
                js_release(p, left);
                js_release(p, right);
                stack[f->top - 2] = result;
                --f->top;
                break;
            }
            case DISCARD: js_release(p, stack[--f->top]); break;
            case VALUE_ONLY: break;
            case COMPLETE:
                js_release(p, f->completion);
                f->completion = stack[--f->top];
                break;
            case ENTER_BLOCK: f->scope = f->pc; break;
            case LEAVE_SCOPES:
                if (!leave_scopes(p, code->unwind.from, code->unwind.until)) return false;
                f->scope = code->unwind.until;
                break;
            case CLEAR_VALUE:
                js_release(p, f->completion);
                f->completion = (js_value){.kind = SB_SCRIPT_UNDEFINED};
                break;
            case FOR_OF_NEXT: {
                cell *source = storage(p, &p->bindings[code->for_of.source]);
                cell *cursor = storage(p, &p->bindings[code->for_of.cursor]);
                cell *binding = storage(p, &p->bindings[code->for_of.binding]);
                if (!source->initialized || !cursor->initialized || cursor->value.kind != SB_SCRIPT_NUMBER)
                    return js_fail(&p->s, SB_SCRIPT_INVALID, code->offset, "invalid iterator");
                bool has; js_value value;
                uint32_t index = (uint32_t)cursor->value.number;
                if (!js_iteration_next(p, source->value, &index, code->offset, &has, &value)) return false;
                if (!has) { f->pc = code->for_of.target; break; }
                cursor->value.number = index;
                if (binding->initialized) js_release(p, binding->value);
                binding->value = value;
                binding->initialized = true;
                break;
            }
            case JUMP: f->pc = code->target; break;
            case JUMP_FALSE: {
                js_value test = stack[--f->top];
                if (!js_truthy(test)) f->pc = code->target;
                js_release(p, test);
                break;
            }
            case SHORT_CIRCUIT: case SHORT_PROPERTY_ASSIGN: case SHORT_COMPUTED_ASSIGN: {
                js_value left = stack[f->top - 1];
                bool keep = code->token == JS_COALESCE
                    ? left.kind != SB_SCRIPT_NULL && left.kind != SB_SCRIPT_UNDEFINED
                    : js_truthy(left) == (code->token == JS_OR);
                if (keep) {
                    if (code->op == SHORT_PROPERTY_ASSIGN) {
                        js_release(p, stack[f->top - 2]);
                        stack[f->top - 2] = left;
                        --f->top;
                    } else if (code->op == SHORT_COMPUTED_ASSIGN) {
                        js_release(p, stack[f->top - 3]);
                        js_release(p, stack[f->top - 2]);
                        stack[f->top - 3] = left;
                        f->top -= 2;
                    }
                    f->pc = code->target;
                } else js_release(p, stack[--f->top]);
                break;
            }
            case CALL:
                if (!invoke(p, code)) return false;
                break;
            case THROW_VALUE: {
                js_value thrown = stack[--f->top];
                js_exception reason = {SB_SCRIPT_UNCAUGHT, code->offset, "uncaught exception"};
                if (!dispatch_throw(p, thrown, reason)) {
                    js_release(p, thrown);
                    return false;
                }
                break;
            }
            case RETURN_VOID: case RETURN_VALUE: {
                js_value result = code->op == RETURN_VALUE
                    ? stack[--f->top] : (js_value){.kind = SB_SCRIPT_UNDEFINED};
                pop_frame(p);
                p->active->stack[p->active->top++] = result;
                break;
            }
        }
    }
    return true;
}

static void run_frames(program *p) {
    while (!execute(p) && p->s.pending.status != SB_SCRIPT_OK) {
        js_exception reason = p->s.pending;
        p->s.pending = (js_exception){0};
        if (!dispatch_throw(p, (js_value){.kind = SB_SCRIPT_UNDEFINED}, reason)) break;
    }
}

/* Failed calls can leave partially constructed frames. Always unwind back
 * to this entry point before releasing its last values. */
static void finish(program *p, frame *entry) {
    while (p->active != entry) pop_frame(p);
    clear_values(p, entry);
    /* An uncaught error or cancellation can bypass block-closing opcodes at
     * script scope. Those lexical cells can no longer be reached by code;
     * release them without polling so iterator roots cannot leak on failure. */
    if (entry == &p->root && p->s.status != SB_SCRIPT_OK) {
        for (size_t i = 0; i < p->used; ++i) {
            binding *b = &p->bindings[i];
            if (b->scope && !b->local && b->global.initialized) {
                js_release(p, b->global.value);
                b->global = (cell){0};
            }
        }
    }
    p->active = NULL;
}

void js_execute(program *p) {
    p->active = &p->root;
    run_frames(p);
    if (p->s.status == SB_SCRIPT_OK) js_publish(p, p->root.completion);
    finish(p, &p->root);
}

/* A host call roots the function and optional argument in a caller frame.
 * Return writes the result there and resumes at the end of the program,
 * without rerunning the top-level statements. */
static void call_function(program *p, js_value function, size_t offset, bool publish,
                          const js_value *argument) {
    js_value slots[2] = {function};
    if (argument) slots[1] = js_retain(*argument);
    frame host = {.stack = slots, .top = argument ? 2 : 1, .pc = p->count};
    p->active = &host;
    instruction call = {.op = CALL, .offset = offset, .argc = argument ? 1 : 0};
    if (invoke(p, &call)) {
        run_frames(p);
        if (publish && p->s.status == SB_SCRIPT_OK) js_publish(p, slots[0]);
    } else if (p->s.pending.status != SB_SCRIPT_OK) {
        js_exception reason = p->s.pending;
        p->s.pending = (js_exception){0};
        dispatch_throw(p, (js_value){.kind = SB_SCRIPT_UNDEFINED}, reason);
    }
    finish(p, &host);
}

void js_call(program *p, js_value function, size_t offset) {
    call_function(p, function, offset, true, NULL);
}

void js_invoke_callback(program *p, size_t function, size_t offset, const js_value *argument) {
    if (function >= p->function_count) {
        js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid callback");
        return;
    }
    call_function(p, (js_value){.kind = SB_SCRIPT_FUNCTION, .function = function},
                  offset, false, argument);
}
