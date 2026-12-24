#include "program.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(FLT_RADIX == 2 && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024,
               "script numbers require binary64 doubles");

void sb_script_result_dispose(sb_script_result *result) {
    if (!result) return;
    free(result->string);
    *result = (sb_script_result){0};
}

sb_script_options sb_script_defaults(void) {
    return (sb_script_options){.source_bytes = 65536, .tokens = 16384, .bindings = 1024,
                               .depth = 128, .memory_bytes = 4 * 1024 * 1024, .steps = 100000,
                               .call_depth = 128};
}

const char *sb_script_status_name(sb_script_status status) {
    switch (status) {
        case SB_SCRIPT_OK: return "OK";
        case SB_SCRIPT_SYNTAX: return "SyntaxError";
        case SB_SCRIPT_REFERENCE: return "ReferenceError";
        case SB_SCRIPT_TYPE: return "TypeError";
        case SB_SCRIPT_LIMIT: return "LimitError";
        case SB_SCRIPT_CANCELLED: return "Cancelled";
        case SB_SCRIPT_INVALID: return "InvalidArgument";
        case SB_SCRIPT_UNCAUGHT: return "UncaughtException";
        case SB_SCRIPT_INVALID_CHARACTER: return "InvalidCharacterError";
        case SB_SCRIPT_RANGE: return "RangeError";
    }
    return "Unknown";
}

bool js_fail(js_state *s, sb_script_status status, size_t offset, const char *message) {
    if (s->status == SB_SCRIPT_OK) {
        s->status = status;
        s->result->offset = offset;
        s->result->message = message;
    }
    return false;
}

bool js_poll_cancel(js_state *s, size_t at) {
    /* A host poll can replace or close the document. Recheck its lifetime
     * before the interpreter resumes any traversal of borrowed storage. */
    if (s->limits.cancelled && s->limits.cancelled(s->limits.context))
        return js_fail(s, SB_SCRIPT_CANCELLED, at, "execution cancelled");
    if (s->host && !s->host->valid(s->host->context))
        return js_fail(s, SB_SCRIPT_INVALID, at, "document retired");
    return true;
}

/* Charge each operation, including scope traversal and binding resets. */
bool js_step(js_state *s, size_t at) {
    if (s->result->steps == s->limits.steps)
        return js_fail(s, SB_SCRIPT_LIMIT, at, "step limit exceeded");
    ++s->result->steps;
    return js_poll_cancel(s, at);
}

void *js_reserve(program *p, size_t count, size_t stride, size_t offset) {
    js_state *s = &p->s;
    size_t remaining = s->limits.memory_bytes - p->live_bytes;
    if (count > remaining / stride && p->objects) {
        if (!js_collect(p, offset)) return NULL;
        remaining = s->limits.memory_bytes - p->live_bytes;
    }
    if (count > remaining / stride) {
        js_fail(s, SB_SCRIPT_LIMIT, offset, "memory limit exceeded");
        return NULL;
    }
    void *memory = calloc(count, stride);
    if (!memory) {
        js_fail(s, SB_SCRIPT_LIMIT, offset, "allocation failed");
        return NULL;
    }
    p->live_bytes += count * stride;
    if (p->live_bytes > s->result->memory_bytes) s->result->memory_bytes = p->live_bytes;
    return memory;
}

/* Compound assignments emit two extra instructions. Scan first so small
 * inputs only pay for the storage they can actually consume. */
/* Count synthetic iterator cells only for lexical for-of headers. */
static bool for_of_ahead(const js_state *source) {
    js_state scan = *source; sb_script_result ignored = {0}; scan.result = &ignored;
    js_token open, declaration, name, word;
    return js_next(&scan, &open) && open.kind == JS_LPAREN &&
           js_next(&scan, &declaration) && (declaration.kind == JS_LET || declaration.kind == JS_CONST) &&
           js_next(&scan, &name) && name.kind == JS_NAME && js_next(&scan, &word) &&
           word.kind == JS_NAME && word.length == 2 && !memcmp(scan.source + word.offset, "of", 2);
}

static bool allocate_program(program *p) {
    js_state *s = &p->s;
    /* Stop sizing at a malformed token. Let the parser report syntax
     * errors in source order, including any that precede that token. */
    sb_script_result ignored = {0};
    js_state scan = *s;
    scan.result = &ignored;
    size_t functions = p->function_count;
    bool header = false;
    struct declaration_depth { size_t parens, braces, brackets; } declarations[129];
    size_t declaration_count = 0, parens = 0, braces = 0, brackets = 0;
    for (;;) {
        js_token t;
        if (!js_poll_cancel(s, scan.cursor)) return false;
        if (!js_next(&scan, &t)) {
            /* Malformed input is diagnosed in source order by the compiler.
             * Cancellation and host retirement must not be swallowed. */
            if (scan.status == SB_SCRIPT_CANCELLED || scan.status == SB_SCRIPT_INVALID)
                return js_fail(s, scan.status, ignored.offset, ignored.message);
            break;
        }
        if (t.kind == JS_EOF) break;
        if (p->tokens == s->limits.tokens)
            return js_fail(s, SB_SCRIPT_LIMIT, t.offset, "token limit exceeded");
        ++p->tokens;
        if (t.kind == JS_FOR && for_of_ahead(&scan)) {
            if (p->slots > s->limits.bindings || s->limits.bindings - p->slots < 2)
                return js_fail(s, SB_SCRIPT_LIMIT, t.offset, "binding limit exceeded");
            p->slots += 2;
        }
        size_t instructions = t.kind == JS_FOR ? 9 :
                              (js_compound_operator(t.kind) || js_logical_assignment(t.kind)) ? 3 :
                              t.kind == JS_COMMA ? 2 : 1;
        bool extra_binding = false;
        if (t.kind == JS_LET || t.kind == JS_CONST) {
            if (declaration_count == sizeof declarations / sizeof declarations[0])
                return js_fail(s, SB_SCRIPT_LIMIT, t.offset, "declaration depth exceeded");
            declarations[declaration_count++] = (struct declaration_depth){parens, braces, brackets};
        } else if (declaration_count &&
                   declarations[declaration_count - 1].parens == parens &&
                   declarations[declaration_count - 1].braces == braces &&
                   declarations[declaration_count - 1].brackets == brackets) {
            if (t.kind == JS_COMMA) extra_binding = true;
            else if (t.kind == JS_SEMI) --declaration_count;
        }
        if (t.kind == JS_LPAREN) ++parens;
        else if (t.kind == JS_RPAREN && parens) --parens;
        else if (t.kind == JS_LBRACE) ++braces;
        else if (t.kind == JS_RBRACE && braces) --braces;
        else if (t.kind == JS_LBRACKET) ++brackets;
        else if (t.kind == JS_RBRACKET && brackets) --brackets;
        if (p->capacity > SIZE_MAX - instructions)
            return js_fail(s, SB_SCRIPT_LIMIT, t.offset, "instruction limit exceeded");
        p->capacity += instructions;
        /* A simple function header contains only its name and parameters. */
        if (t.kind == JS_FUNCTION) { ++functions; header = true; }
        if (t.kind == JS_RPAREN) header = false;
        if (extra_binding || t.kind == JS_LET || t.kind == JS_CONST || t.kind == JS_CATCH || (header && t.kind == JS_NAME)) {
            if (p->slots == s->limits.bindings)
                return js_fail(s, SB_SCRIPT_LIMIT, t.offset, "binding limit exceeded");
            ++p->slots;
        }
    }
    if (p->capacity && !(p->code = js_reserve(p, p->capacity, sizeof(*p->code), 0))) return false;
    if (functions) {
        p->functions = js_reserve(p, functions, sizeof(*p->functions), 0);
        if (!p->functions) return false;
    }
    if (p->slots) {
        p->bindings = js_reserve(p, p->slots, sizeof(*p->bindings), 0);
        if (!p->bindings) return false;
        p->buckets = js_reserve(p, p->slots, sizeof(*p->buckets), 0);
        if (!p->buckets) return false;
    }
    return true;
}

bool js_matches(const program *p, size_t offset, size_t length, const char *name) {
    return length == strlen(name) && !memcmp(p->s.source + offset, name, length);
}

bool js_builtin(const program *p, size_t offset, size_t length, js_value *value) {
    if (js_matches(p, offset, length, "Array"))
        *value = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = JS_INTRINSIC_FUNCTION,
                            .method = JS_INTRINSIC_ARRAY, .instance = JS_INTRINSIC_ARRAY};
    else if (js_matches(p, offset, length, "undefined"))
        *value = (js_value){.kind = SB_SCRIPT_UNDEFINED, .number = 0};
    else if (js_matches(p, offset, length, "NaN"))
        *value = (js_value){.kind = SB_SCRIPT_NUMBER, .number = NAN};
    else if (js_matches(p, offset, length, "Infinity"))
        *value = (js_value){.kind = SB_SCRIPT_NUMBER, .number = INFINITY};
    else return false;
    return true;
}

static size_t name_hash(const char *name, size_t length) {
    size_t hash = 0;
    for (size_t i = 0; i < length; ++i) hash = hash * 31 + (unsigned char)name[i];
    return hash;
}

/* Declarations search only the current scope. Reads and writes search
 * enclosing scopes too, once the whole declaration set is known. */
static bool lookup(program *p, const char *name, size_t offset, size_t length,
                   size_t scope, bool parents, size_t *bucket, size_t *found) {
    *found = 0;
    if (!p->slots) return true;
    size_t hash = name_hash(name, length);
    for (;;) {
        *bucket = (hash + scope) % p->slots;
        for (size_t i = p->buckets[*bucket]; i; ) {
            if (!js_step(&p->s, offset)) return false;
            const binding *b = &p->bindings[i - 1];
            if (b->scope == scope && length == b->length &&
                !memcmp(name, p->s.source + b->offset, length)) {
                *found = i;
                return true;
            }
            i = b->next;
        }
        if (!parents || !scope) return true;
        if (!js_step(&p->s, offset)) return false;
        scope = p->code[scope - 1].block.parent;
    }
}

bool js_lookup(program *p, size_t offset, size_t length, size_t scope,
               bool parents, size_t *bucket, size_t *found) {
    return lookup(p, p->s.source + offset, offset, length, scope, parents, bucket, found);
}

static void free_tables(program *p) {
    free(p->root.stack);
    free(p->functions);
    free(p->buckets);
    free(p->bindings);
    free(p->code);
}

static void dispose_program(program *p) {
    if (p->s.host) p->host.detach(p->host.context);
    for (size_t i = 0; i < p->used; ++i)
        if (p->bindings[i].global.initialized) js_release(p, p->bindings[i].global.value);
    for (size_t i = 0; i < p->count; ++i)
        if (p->code[i].op == PUSH) js_release(p, p->code[i].literal);
    js_free_objects(p);
    free_tables(p);
}

static bool prepare(program *p, const char *source, size_t length,
                    const sb_script_options *options, sb_script_result *result) {
    *result = (sb_script_result){.message = ""};
    *p = (program){.s = {.source = source, .length = length, .result = result,
                         .limits = options ? *options : sb_script_defaults()}};
    if (p->s.limits.depth > 128) p->s.limits.depth = 128;
    if (!source && length) return js_fail(&p->s, SB_SCRIPT_INVALID, 0, "missing source");
    if (length > p->s.limits.source_bytes || length == SIZE_MAX)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, p->s.limits.source_bytes, "source limit exceeded");
    return true;
}

sb_script_status sb_script_run(const char *source, size_t length, const sb_script_options *options,
                               sb_script_result *result) {
    if (!result) return SB_SCRIPT_INVALID;
    program p;
    if (prepare(&p, source, length, options, result) && allocate_program(&p) && js_compile(&p))
        js_execute(&p);
    dispose_program(&p);
    return p.s.status;
}

struct sb_script_realm {
    program script;
    char *source;
    /* Start of each additional script. The first implicitly starts at 0. */
    size_t *starts, additional;
};

static void release_stack(program *p) {
    free(p->root.stack);
    p->live_bytes -= p->stack_size * sizeof(js_value);
    p->root = (frame){0};
    p->stack_size = 0;
}

sb_script_status sb_script_realm_create(const char *source, size_t length,
                                        const sb_script_options *options,
                                        sb_script_realm **out, sb_script_result *result) {
    return js_realm_create(source, length, options, NULL, NULL, out, result);
}

sb_script_status js_realm_create(const char *source, size_t length,
                                 const sb_script_options *options, const js_host *host,
                                 void *owner, sb_script_realm **out, sb_script_result *result) {
    if (out) *out = NULL;
    if (!result) return SB_SCRIPT_INVALID;
    if (!out) {
        *result = (sb_script_result){.message = "missing realm output"};
        return SB_SCRIPT_INVALID;
    }
    program initial;
    if (!prepare(&initial, source, length, options, result)) return initial.s.status;
    sb_script_realm *realm = js_reserve(&initial, 1, sizeof(*realm), 0);
    if (!realm) return initial.s.status;
    program *p = &realm->script;
    *p = initial;
    if (length) {
        realm->source = js_reserve(p, length, 1, 0);
        if (!realm->source) {
            sb_script_status status = p->s.status;
            free(realm);
            return status;
        }
        memcpy(realm->source, source, length);
    }
    p->s.source = realm->source;
    if (host) {
        p->host = *host;
        if (!p->host.attach(p, owner)) {
            sb_script_status status = p->s.status;
            free(realm->source);
            free(realm);
            return status;
        }
        p->s.host = &p->host;
        p->host.running(p, true);
    }
    if (allocate_program(p) && js_compile(p)) js_execute(p);
    if (p->s.host) p->host.running(p, false);
    if (p->s.status != SB_SCRIPT_OK) {
        sb_script_status status = p->s.status;
        dispose_program(p);
        free(realm->source);
        free(realm);
        return status;
    }
    /* The top-level operand stack is never needed after initialization.
     * Functions use independent frames even if the script had no operands. */
    release_stack(p);
    p->s.result = NULL;
    *out = realm;
    return SB_SCRIPT_OK;
}

static program *enter_realm(sb_script_realm *realm, sb_script_result *result, bool host_only) {
    if (!result) return NULL;
    /* A poll may attempt a nested call with the original output pointer. */
    if (realm && realm->script.s.result == result) return NULL;
    if (!realm || realm->script.s.result || (host_only && !realm->script.s.host)) {
        *result = (sb_script_result){.message = "invalid or busy realm call"};
        return NULL;
    }
    program *p = &realm->script;
    *result = (sb_script_result){.message = "", .memory_bytes = p->live_bytes};
    p->s.result = result;
    p->s.status = SB_SCRIPT_OK;
    p->s.pending = (js_exception){0};
    p->s.uncaught = false;
    if (p->s.host) p->host.running(p, true);
    if (p->s.host && !p->host.valid(p->host.context))
        js_fail(&p->s, SB_SCRIPT_INVALID, 0, "document retired");
    return p;
}

/* Internal offsets are stable across all units. Translate once, including
 * exceptions which crossed a call boundary or a host callback. */
static void locate(const sb_script_realm *realm, sb_script_result *result) {
    size_t lo = 0, hi = realm->additional;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (realm->starts[mid] <= result->offset) lo = mid + 1;
        else hi = mid;
    }
    result->source_index = lo;
    if (lo) result->offset -= realm->starts[lo - 1];
}

static sb_script_status leave_realm(sb_script_realm *realm) {
    program *p = &realm->script;
    if (p->s.host) p->host.running(p, false);
    if (p->s.status != SB_SCRIPT_OK) locate(realm, p->s.result);
    p->s.result = NULL;
    return p->s.status;
}

sb_script_status js_realm_enter(sb_script_realm *realm, void (*task)(program *, void *),
                                void *context, js_exception *reported, sb_script_result *result) {
    if (!task) {
        if (result && (!realm || realm->script.s.result != result))
            *result = (sb_script_result){.message = "missing realm task"};
        return SB_SCRIPT_INVALID;
    }
    program *p = enter_realm(realm, result, true);
    if (!p) return SB_SCRIPT_INVALID;
    if (p->s.status == SB_SCRIPT_OK) task(p, context);
    sb_script_status status = leave_realm(realm);
    /* Recoverable listener errors leave staged writes intact. Report them
     * only after the host has observed the task's terminal status. */
    if (status != SB_SCRIPT_OK || reported->status == SB_SCRIPT_OK) return status;
    result->message = reported->message;
    result->offset = reported->offset;
    locate(realm, result);
    return reported->status;
}

/* A candidate borrows old literals and global values until every declaration
 * is known. During compilation only new literals can require cleanup. The
 * old heap stays exclusively with the committed program until the swap. */
static bool compile_unit(sb_script_realm *next, const sb_script_realm *realm,
                         const char *source, size_t length) {
    const program *old = &realm->script;
    program *p = &next->script;
    size_t start = old->s.length;
    if (!source && length) return js_fail(&p->s, SB_SCRIPT_INVALID, start, "missing source");
    if (length > p->s.limits.source_bytes - start || length == SIZE_MAX - start)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, p->s.limits.source_bytes, "source limit exceeded");
    if (!js_poll_cancel(&p->s, start)) return false;
    next->additional = realm->additional + 1;
    next->starts = js_reserve(p, next->additional, sizeof(size_t), start);
    if (!next->starts) return false;
    if (realm->additional)
        memcpy(next->starts, realm->starts, realm->additional * sizeof(size_t));
    next->starts[realm->additional] = start;

    /* Identifiers and property keys keep their byte offsets. Both lexer
     * passes begin at the new boundary, even after a line comment at EOF. */
    p->s.cursor = start;
    p->s.length = start + length;
    if (p->s.length) {
        next->source = js_reserve(p, p->s.length, 1, start);
        if (!next->source) return false;
        if (start) memcpy(next->source, realm->source, start);
        if (length) memcpy(next->source + start, source, length);
    }
    p->s.source = next->source;
    p->capacity = old->capacity;
    p->tokens = old->tokens;
    p->function_count = old->function_count;
    p->slots = old->slots;
    if (!allocate_program(p)) return false;
    if (old->function_count)
        memcpy(p->functions, old->functions, old->function_count * sizeof(routine));
    if (old->count) memcpy(p->code, old->code, old->count * sizeof(instruction));
    p->count = old->count;
    p->root.pc = old->count;
    /* Keep cached indices and routine IDs stable. Only hash chains depend
     * on the new table size. Each old scope still names the same block. */
    for (size_t i = 0; i < old->used; ++i) {
        if (!js_step(&p->s, start)) return false;
        binding *b = &p->bindings[i];
        *b = old->bindings[i];
        /* Hidden loop cells have no source name and never enter lookup chains. */
        if (!b->length) { ++p->used; continue; }
        size_t bucket = (name_hash(p->s.source + b->offset, b->length) + b->scope) % p->slots;
        b->next = p->buckets[bucket];
        p->buckets[bucket] = ++p->used;
    }
    return js_compile(p) && js_poll_cancel(&p->s, p->s.length);
}

static void commit_unit(sb_script_realm *realm, sb_script_realm *next) {
    program *old = &realm->script, *p = &next->script;
    /* A new function declaration can replace a prior assignment, even a
     * string. All other old value and literal ownership transfers intact. */
    for (size_t i = 0; i < old->used; ++i) {
        const cell *before = &old->bindings[i].global;
        if (before->initialized && before->value.kind == SB_SCRIPT_STRING &&
            p->bindings[i].global.value.kind == SB_SCRIPT_FUNCTION)
            js_release(p, before->value);
    }
    p->live_bytes -= old->s.length + realm->additional * sizeof(size_t) +
                     old->capacity * sizeof(instruction) + old->function_count * sizeof(routine) +
                     old->slots * (sizeof(binding) + sizeof(size_t));
    p->objects = old->objects;
    p->last_instance = old->last_instance;
    p->host = old->host;
    free_tables(old);
    free(realm->source);
    free(realm->starts);
    *realm = *next;
}

sb_script_status sb_script_realm_eval(sb_script_realm *realm, const char *source,
                                      size_t length, sb_script_result *result) {
    program *p = enter_realm(realm, result, false);
    if (!p) return SB_SCRIPT_INVALID;
    if (p->s.status != SB_SCRIPT_OK) return leave_realm(realm);
    if (p->host.can_eval && !p->host.can_eval(p->host.context)) {
        result->message = "busy document or pending microtasks";
        leave_realm(realm);
        return SB_SCRIPT_INVALID;
    }
    size_t start = p->s.length;
    if (p->objects && !js_collect(p, start)) {
        sb_script_status status = leave_realm(realm);
        result->source_index = realm->additional + 1;
        result->offset = 0;
        return status;
    }
    sb_script_realm next = {.script = {.s = p->s, .live_bytes = p->live_bytes}};
    if (!compile_unit(&next, realm, source, length)) {
        program *failed = &next.script;
        for (size_t i = p->count; i < failed->count; ++i)
            if (failed->code[i].op == PUSH) js_release(failed, failed->code[i].literal);
        free_tables(failed);
        free(next.source);
        free(next.starts);
        size_t local = result->offset >= start ? result->offset - start : 0;
        p->s.status = failed->s.status;
        sb_script_status status = leave_realm(realm);
        result->offset = local;
        result->source_index = realm->additional + 1;
        return status;
    }
    commit_unit(realm, &next);
    result->source_index = realm->additional;
    js_execute(p);
    release_stack(p);
    return leave_realm(realm);
}

sb_script_status sb_script_realm_call(sb_script_realm *realm, const char *name,
                                      size_t length, sb_script_result *result) {
    if (!name || !length) {
        if (result && (!realm || realm->script.s.result != result))
            *result = (sb_script_result){.message = "invalid or busy realm call"};
        return SB_SCRIPT_INVALID;
    }
    program *p = enter_realm(realm, result, false);
    if (!p) return SB_SCRIPT_INVALID;
    if (p->s.status != SB_SCRIPT_OK) return leave_realm(realm);
    size_t bucket, found;
    if (length > p->s.limits.source_bytes || length == SIZE_MAX)
        js_fail(&p->s, SB_SCRIPT_LIMIT, 0, "callback name too long");
    else if (length > p->s.length)
        js_fail(&p->s, SB_SCRIPT_REFERENCE, 0, "unknown callback");
    else if (js_step(&p->s, 0) && lookup(p, name, 0, length, 0, false, &bucket, &found)) {
        if (!found) js_fail(&p->s, SB_SCRIPT_REFERENCE, 0, "unknown callback");
        else {
            binding *b = &p->bindings[found - 1];
            if (b->global.value.kind != SB_SCRIPT_FUNCTION || b->global.value.function == SIZE_MAX)
                js_fail(&p->s, SB_SCRIPT_TYPE, b->offset, "value is not callable");
            else js_call(p, b->global.value, b->offset);
        }
    }
    return leave_realm(realm);
}

sb_script_status js_realm_flush(sb_script_realm *realm) {
    if (!realm || realm->script.s.result || !realm->script.host.flush)
        return SB_SCRIPT_INVALID;
    program *p = &realm->script;
    /* A host rebuild can call out to measurement and focus handlers.
     * Keep the usual busy guard in place until publication is complete. */
    sb_script_result guard = {0};
    p->s.result = &guard;
    sb_script_status status = p->host.flush(p);
    p->s.result = NULL;
    return status;
}

sb_script_status sb_script_realm_destroy(sb_script_realm *realm) {
    if (!realm) return SB_SCRIPT_OK;
    if (realm->script.s.result) return SB_SCRIPT_INVALID;
    dispose_program(&realm->script);
    free(realm->source);
    free(realm->starts);
    free(realm);
    return SB_SCRIPT_OK;
}
