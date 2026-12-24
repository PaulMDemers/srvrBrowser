#include "program.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>

/* Source keys use offsets because a realm can relocate its source. Error
 * property keys instead borrow static strings for the entire process. */
typedef struct property {
    struct property *next;
    const char *static_key;
    js_string *dynamic_key; /* Owned UTF-16 key for computed properties. */
    size_t offset, length;
    js_value value;
} property;

typedef struct js_object {
    struct js_object *next, *pending;
    property *fields;
    size_t host_id;
    uint32_t array_length;
    bool marked, array;
} js_object;

/* Payload objects alone pay for the size field and alignment padding. */
typedef struct {
    js_object object;
    size_t bytes;
    _Alignas(max_align_t) unsigned char data[];
} host_payload;

bool js_new_object(program *p, size_t offset, js_value *out) {
    js_object *obj = js_reserve(p, 1, sizeof(*obj), offset);
    if (!obj) return false;
    obj->next = p->objects;
    p->objects = obj;
    *out = (js_value){.kind = SB_SCRIPT_OBJECT, .object = obj};
    return true;
}

bool js_new_array(program *p, size_t offset, js_value *out) {
    if (!js_new_object(p, offset, out)) return false;
    out->object->array = true;
    return true;
}
bool js_is_array(js_value value) {
    return value.kind == SB_SCRIPT_OBJECT && value.object && !value.object->host_id && value.object->array;
}
bool js_is_plain_object(js_value value) {
    return value.kind == SB_SCRIPT_OBJECT && value.object && !value.object->host_id && !value.object->array;
}

/* LengthOfArrayLike for plain objects and the primitive length values this
 * interpreter can convert without invoking user code. */
bool js_array_like_length(program *p, js_value object, size_t offset, uint32_t *out) {
    js_value key, value;
    if (!js_ascii_string(p, "length", offset, &key)) return false;
    bool ok = js_read_computed(p, offset, object, key, false, &value);
    js_release(p, key);
    if (!ok) return false;
    double number;
    switch (value.kind) {
    case SB_SCRIPT_UNDEFINED: number = NAN; break;
    case SB_SCRIPT_NULL: number = 0; break;
    case SB_SCRIPT_BOOLEAN: number = value.number != 0; break;
    case SB_SCRIPT_NUMBER: number = value.number; break;
    case SB_SCRIPT_STRING:
        ok = js_string_number(p, value.string, offset, &number);
        break;
    default:
        ok = js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported array-like length coercion");
        break;
    }
    js_release(p, value);
    if (!ok) return false;
    if (isnan(number) || number <= 0) { *out = 0; return true; }
    number = trunc(number);
    if (number > UINT32_MAX)
        return js_raise(&p->s, SB_SCRIPT_RANGE, offset, "array length exceeded");
    *out = (uint32_t)number;
    return true;
}
uint32_t js_array_length(js_value value) { return value.object->array_length; }
bool js_array_literal_length(program *p, js_value value, size_t length, size_t offset) {
    if (value.kind != SB_SCRIPT_OBJECT || !value.object || !value.object->array || length > UINT32_MAX)
        return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid array literal");
    value.object->array_length = (uint32_t)length;
    return true;
}

/* The object list is a weak cache: it keeps no extra GC roots, so a later
 * lookup can create a new wrapper after an unreachable one is collected. */
bool js_host_object(program *p, size_t host_id, size_t offset, js_value *out) {
    if (!host_id || host_id == SIZE_MAX)
        return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid host identity");
    for (js_object *obj = p->objects; obj; obj = obj->next) {
        if (!js_step(&p->s, offset)) return false;
        if (obj->host_id == host_id) {
            *out = (js_value){.kind = SB_SCRIPT_OBJECT, .object = obj};
            return true;
        }
    }
    if (!js_new_object(p, offset, out)) return false;
    out->object->host_id = host_id;
    return true;
}

size_t js_host_id(js_value value) {
    return value.kind == SB_SCRIPT_OBJECT && value.object ? value.object->host_id : 0;
}

void *js_new_host_payload(program *p, size_t bytes, size_t offset, js_value *out) {
    if (bytes > SIZE_MAX - sizeof(host_payload)) {
        js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "host payload too large");
        return NULL;
    }
    /* Keep weak-wrapper searches bounded during long-lived event churn. */
    if (p->payloads_since_gc >= 32 && !js_collect(p, offset)) return NULL;
    host_payload *payload = js_reserve(p, 1, sizeof(*payload) + bytes, offset);
    if (!payload) return NULL;
    ++p->payloads_since_gc;
    payload->bytes = bytes;
    payload->object.host_id = SIZE_MAX;
    payload->object.next = p->objects;
    p->objects = &payload->object;
    *out = (js_value){.kind = SB_SCRIPT_OBJECT, .object = &payload->object};
    return payload->data;
}

void *js_host_payload(js_value base) {
    if ((base.kind != SB_SCRIPT_OBJECT && base.kind != SB_SCRIPT_FUNCTION) ||
        (base.kind == SB_SCRIPT_FUNCTION && !base.object_receiver) ||
        !base.object || base.object->host_id != SIZE_MAX) return NULL;
    return ((host_payload *)base.object)->data;
}

static bool lookup(program *p, const char *key, size_t length, size_t offset,
                   js_value base, property **found) {
    for (property *field = base.object->fields; field; field = field->next) {
        if (!js_step(&p->s, offset)) return false;
        if (field->length != length) continue;
        size_t i = 0;
        while (i < field->length) {
            if (i && !js_step(&p->s, offset)) return false;
            size_t count = field->length - i;
            if (count > 64) count = 64;
            if (field->dynamic_key) {
                size_t j = 0;
                while (j < count && field->dynamic_key->units[i + j] == (unsigned char)key[i + j]) ++j;
                if (j != count) break;
            } else {
                const char *stored = field->static_key ? field->static_key : p->s.source + field->offset;
                if (memcmp(stored + i, key + i, count)) break;
            }
            i += count;
        }
        if (i == field->length) {
            *found = field;
            return true;
        }
    }
    *found = NULL;
    return true;
}

/* Computed keys are UTF-16; source-defined names in this subset are ASCII. */
static bool lookup_computed(program *p, js_string *key, size_t offset, js_value base, property **found) {
    for (property *field = base.object->fields; field; field = field->next) {
        if (!js_step(&p->s, offset)) return false;
        if (field->length != key->length) continue;
        size_t i = 0;
        const char *stored = field->dynamic_key ? NULL :
                             field->static_key ? field->static_key : p->s.source + field->offset;
        while (i < key->length) {
            if (i % 64 == 0 && !js_step(&p->s, offset)) return false;
            uint16_t unit = field->dynamic_key ? field->dynamic_key->units[i] : (unsigned char)stored[i];
            if (unit != key->units[i]) break;
            ++i;
        }
        if (i == key->length) { *found = field; return true; }
    }
    *found = NULL;
    return true;
}

/* Canonical array indices exclude leading zeros and 2^32-1. */
static bool array_index(const uint16_t *units, size_t length, uint32_t *index) {
    if (!length || (length > 1 && units[0] == '0')) return false;
    uint32_t value = 0;
    for (size_t i = 0; i < length; ++i) {
        uint16_t c = units[i];
        if (c < '0' || c > '9' || value > (UINT32_MAX - (c - '0')) / 10) return false;
        value = value * 10 + (c - '0');
    }
    if (value == UINT32_MAX) return false;
    *index = value; return true;
}
static bool array_length_key(const js_string *key) {
    static const char text[] = "length";
    if (key->length != sizeof(text) - 1) return false;
    for (size_t i = 0; i < sizeof(text) - 1; ++i)
        if (key->units[i] != (unsigned char)text[i]) return false;
    return true;
}
static void release_field(program *p, property *field) {
    js_release(p, field->value);
    if (field->dynamic_key)
        js_release(p, (js_value){.kind = SB_SCRIPT_STRING, .string = field->dynamic_key});
    p->live_bytes -= sizeof(*field);
    free(field);
}
static bool stored_array_index(program *p, const property *field, uint32_t *index) {
    if (field->dynamic_key) return array_index(field->dynamic_key->units, field->length, index);
    const char *key = field->static_key ? field->static_key : p->s.source + field->offset;
    if (!field->length || field->length > 10 || (field->length > 1 && key[0] == '0')) return false;
    uint16_t units[10];
    for (size_t i = 0; i < field->length; ++i) units[i] = (unsigned char)key[i];
    return array_index(units, field->length, index);
}
/* The caller roots the array. Return a retained value only for a present
 * own indexed slot; this distinguishes holes from explicit undefined. */
bool js_array_own_index(program *p, js_value array, uint32_t at, size_t offset,
                        bool *present, js_value *out) {
    *present = false;
    for (property *field = array.object->fields; field; field = field->next) {
        uint32_t index;
        if (!js_step(&p->s, offset)) return false;
        if (stored_array_index(p, field, &index) && index == at) {
            *present = true;
            *out = js_retain(field->value);
            break;
        }
    }
    return true;
}
static bool set_array_length(program *p, js_object *object, js_value value, size_t offset) {
    double number;
    switch (value.kind) {
        case SB_SCRIPT_NUMBER: number = value.number; break;
        case SB_SCRIPT_BOOLEAN: number = value.number != 0; break;
        case SB_SCRIPT_NULL: number = 0; break;
        case SB_SCRIPT_STRING:
            if (!js_string_number(p, value.string, offset, &number)) return false;
            break;
        default: return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid array length");
    }
    if (!isfinite(number) || number < 0 || number > UINT32_MAX || trunc(number) != number)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid array length");
    uint32_t length = (uint32_t)number;
    if (length < object->array_length) {
        /* Charge before mutating, so an interrupted scan cannot partially truncate. */
        for (property *f = object->fields; f; f = f->next)
            if (!js_step(&p->s, offset)) return false;
        property **link = &object->fields;
        while (*link) {
            property *f = *link; uint32_t index;
            if (stored_array_index(p, f, &index) && index >= length) {
                *link = f->next; release_field(p, f);
            } else link = &f->next;
        }
    }
    object->array_length = length;
    return true;
}

bool js_is_prototype_key(const js_string *key) {
    static const char proto[] = "__proto__";
    if (key->length != sizeof proto - 1) return false;
    size_t i = 0;
    while (i < sizeof proto - 1 && key->units[i] == (unsigned char)proto[i]) ++i;
    return i == sizeof proto - 1;
}

bool js_normalize_computed_key(program *p, size_t offset, js_value key, js_value *converted) {
    if (!js_property_key(p, key, offset, converted)) return false;
    if (js_is_prototype_key(converted->string)) {
        js_release(p, *converted);
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported prototype property");
    }
    return true;
}

static bool computed_key(program *p, size_t offset, js_value base, js_value key, js_value *converted) {
    if (base.kind == SB_SCRIPT_NULL || base.kind == SB_SCRIPT_UNDEFINED)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "expected plain object");
    if (base.kind != SB_SCRIPT_OBJECT || base.object->host_id)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported computed property receiver");
    return js_normalize_computed_key(p, offset, key, converted);
}

/* Snapshot strings, indexed arrays, and explicitly supported collections.
 * The source remains in the caller frame. Root both the destination and each
 * current item while allocation may collect weak host wrappers. */
bool js_array_from(program *p, const js_value *args, size_t argc, size_t offset, js_value *out) {
    if (!argc) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing Array.from source");
    if (argc > 1 && args[1].kind != SB_SCRIPT_UNDEFINED)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported Array.from mapping");
    js_value source = args[0];
    bool array = js_is_array(source), string = source.kind == SB_SCRIPT_STRING;
    bool plain = js_is_plain_object(source);
    bool primitive = source.kind == SB_SCRIPT_NUMBER || source.kind == SB_SCRIPT_BOOLEAN;
    size_t id = array || string || plain || primitive ? 0 : js_host_id(source);
    uint32_t length = 0;
    if (array) length = source.object->array_length;
    else if (plain) {
        if (!js_array_like_length(p, source, offset, &length)) return false;
    } else if (!string && !primitive) {
        if (!id || !p->host.indexed_length || !p->host.read_index)
            return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported Array.from source");
        if (!p->host.indexed_length(p, source, offset, &length)) return false;
    }
    js_value roots[2] = {{0}, {0}};
    if (!js_new_array(p, offset, &roots[0])) return false;
    frame root = {.caller = p->active, .stack = roots, .top = 2};
    p->active = &root;
    bool ok = true;
    uint32_t cursor = 0;
    for (uint32_t i = 0;; ++i) {
        if (!string && i >= length) break;
        if (!js_step(&p->s, offset)) { ok = false; break; }
        js_value key = {.kind = SB_SCRIPT_NUMBER, .number = i};
        if (string) {
            bool has;
            ok = js_iteration_next(p, source, &cursor, offset, &has, &roots[1]);
            if (!ok || !has) break;
        } else if (array || plain) ok = js_read_computed(p, offset, source, key, false, &roots[1]);
        else ok = p->host.read_index(p, offset, id, source, i, &roots[1]);
        if (!ok) break;
        ok = js_write_computed(p, offset, roots[0], key, roots[1]);
        js_release(p, roots[1]);
        roots[1] = (js_value){.kind = SB_SCRIPT_UNDEFINED};
        if (!ok) break;
    }
    p->active = root.caller;
    if (ok) *out = roots[0];
    return ok;
}

static unsigned array_method_key(const js_string *key) {
    static const struct { const char *name; unsigned method; } names[] = {
        {"push", JS_INTRINSIC_ARRAY_PUSH}, {"pop", JS_INTRINSIC_ARRAY_POP},
        {"includes", JS_INTRINSIC_ARRAY_INCLUDES}, {"indexOf", JS_INTRINSIC_ARRAY_INDEX_OF},
        {"slice", JS_INTRINSIC_ARRAY_SLICE}, {"join", JS_INTRINSIC_ARRAY_JOIN},
        {"at", JS_INTRINSIC_ARRAY_AT}, {"reverse", JS_INTRINSIC_ARRAY_REVERSE},
        {"concat", JS_INTRINSIC_ARRAY_CONCAT}, {"fill", JS_INTRINSIC_ARRAY_FILL},
        {"lastIndexOf", JS_INTRINSIC_ARRAY_LAST_INDEX_OF}, {"toReversed", JS_INTRINSIC_ARRAY_TO_REVERSED},
        {"with", JS_INTRINSIC_ARRAY_WITH}, {"copyWithin", JS_INTRINSIC_ARRAY_COPY_WITHIN},
        {"shift", JS_INTRINSIC_ARRAY_SHIFT}, {"unshift", JS_INTRINSIC_ARRAY_UNSHIFT},
        {"toSpliced", JS_INTRINSIC_ARRAY_TO_SPLICED}, {"splice", JS_INTRINSIC_ARRAY_SPLICE},
        {"flat", JS_INTRINSIC_ARRAY_FLAT}, {"toSorted", JS_INTRINSIC_ARRAY_TO_SORTED},
        {"sort", JS_INTRINSIC_ARRAY_SORT}, {"forEach", JS_INTRINSIC_ARRAY_FOR_EACH},
        {"map", JS_INTRINSIC_ARRAY_MAP}, {"filter", JS_INTRINSIC_ARRAY_FILTER},
        {"some", JS_INTRINSIC_ARRAY_SOME}, {"every", JS_INTRINSIC_ARRAY_EVERY},
        {"find", JS_INTRINSIC_ARRAY_FIND}, {"findIndex", JS_INTRINSIC_ARRAY_FIND_INDEX},
        {"findLast", JS_INTRINSIC_ARRAY_FIND_LAST}, {"findLastIndex", JS_INTRINSIC_ARRAY_FIND_LAST_INDEX},
        {"reduce", JS_INTRINSIC_ARRAY_REDUCE}, {"reduceRight", JS_INTRINSIC_ARRAY_REDUCE_RIGHT},
        {"flatMap", JS_INTRINSIC_ARRAY_FLAT_MAP}
    };
    for (size_t n = 0; n < sizeof names / sizeof names[0]; ++n) {
        size_t length = strlen(names[n].name), i = 0;
        if (key->length != length) continue;
        while (i < length && key->units[i] == (unsigned char)names[n].name[i]) ++i;
        if (i == length) return names[n].method;
    }
    return 0;
}
static js_value array_method_value(unsigned method, js_value base, bool bind) {
    js_value value = {.kind = SB_SCRIPT_FUNCTION, .function = JS_INTRINSIC_FUNCTION,
                      .method = method, .instance = method};
    if (bind) { value.object_receiver = true; value.object = base.object; }
    return value;
}

static unsigned string_method_key(const program *p, size_t offset, size_t source_length, const js_string *key) {
    static const struct { const char *name; unsigned method; } names[] = {
        {"at", JS_INTRINSIC_STRING_AT}, {"codePointAt", JS_INTRINSIC_STRING_CODE_POINT_AT},
        {"startsWith", JS_INTRINSIC_STRING_STARTS_WITH}, {"endsWith", JS_INTRINSIC_STRING_ENDS_WITH},
        {"includes", JS_INTRINSIC_STRING_INCLUDES}, {"indexOf", JS_INTRINSIC_STRING_INDEX_OF},
        {"lastIndexOf", JS_INTRINSIC_STRING_LAST_INDEX_OF}, {"slice", JS_INTRINSIC_STRING_SLICE},
        {"substring", JS_INTRINSIC_STRING_SUBSTRING}, {"substr", JS_INTRINSIC_STRING_SUBSTR},
        {"charAt", JS_INTRINSIC_STRING_CHAR_AT},
        {"charCodeAt", JS_INTRINSIC_STRING_CHAR_CODE_AT}, {"split", JS_INTRINSIC_STRING_SPLIT},
        {"trim", JS_INTRINSIC_STRING_TRIM}, {"trimStart", JS_INTRINSIC_STRING_TRIM_START},
        {"trimEnd", JS_INTRINSIC_STRING_TRIM_END}, {"trimLeft", JS_INTRINSIC_STRING_TRIM_START},
        {"trimRight", JS_INTRINSIC_STRING_TRIM_END}, {"replace", JS_INTRINSIC_STRING_REPLACE},
        {"replaceAll", JS_INTRINSIC_STRING_REPLACE_ALL}, {"padStart", JS_INTRINSIC_STRING_PAD_START},
        {"padEnd", JS_INTRINSIC_STRING_PAD_END}, {"concat", JS_INTRINSIC_STRING_CONCAT},
        {"repeat", JS_INTRINSIC_STRING_REPEAT}, {"isWellFormed", JS_INTRINSIC_STRING_IS_WELL_FORMED},
        {"toWellFormed", JS_INTRINSIC_STRING_TO_WELL_FORMED}
    };
    for (size_t n = 0; n < sizeof names / sizeof names[0]; ++n) {
        if (!key) {
            if (js_matches(p, offset, source_length, names[n].name)) return names[n].method;
        } else {
            size_t length = strlen(names[n].name), i = 0;
            if (key->length != length) continue;
            while (i < length && key->units[i] == (unsigned char)names[n].name[i]) ++i;
            if (i == length) return names[n].method;
        }
    }
    return 0;
}
static js_value string_method_value(unsigned method, js_value base, bool bind) {
    js_value value = {.kind = SB_SCRIPT_FUNCTION, .function = JS_INTRINSIC_FUNCTION,
                      .method = method, .instance = method};
    if (bind) {
        value.string_receiver = true;
        value.string = base.string;
        return js_retain(value);
    }
    return value;
}

bool js_read_computed(program *p, size_t offset, js_value base, js_value key, bool bind_method, js_value *out) {
    js_value converted;
    if (base.kind == SB_SCRIPT_STRING) {
        /* A finite, nonnegative integer smaller than the string length is a
         * canonical index; all other numeric keys cannot name a string unit. */
        if (key.kind == SB_SCRIPT_NUMBER) {
            double number = key.number;
            *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
            if (isfinite(number) && number >= 0 && trunc(number) == number &&
                number < (double)base.string->length) {
                js_string *unit = js_create_string(p, 1, offset);
                if (!unit) return false;
                unit->units[0] = base.string->units[(size_t)number];
                *out = (js_value){.kind = SB_SCRIPT_STRING, .string = unit};
            }
            return true;
        }
        if (!js_normalize_computed_key(p, offset, key, &converted)) return false;
        const js_string *str = converted.string;
        if (array_length_key(str)) {
            js_release(p, converted);
            *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = (double)base.string->length};
            return true;
        }
        unsigned method = string_method_key(p, 0, 0, str);
        if (method) {
            js_release(p, converted);
            *out = string_method_value(method, base, bind_method);
            return true;
        }
        bool valid = str->length && (str->length == 1 || str->units[0] != '0');
        size_t index = 0;
        for (size_t i = 0; valid && i < str->length; ++i) {
            if (!js_step(&p->s, offset)) { js_release(p, converted); return false; }
            uint16_t c = str->units[i];
            if (c < '0' || c > '9' || index > (SIZE_MAX - (c - '0')) / 10) valid = false;
            else {
                index = index * 10 + (c - '0');
                if (index >= base.string->length) valid = false;
            }
        }
        js_release(p, converted);
        *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
        if (valid) {
            js_string *unit = js_create_string(p, 1, offset);
            if (!unit) return false;
            unit->units[0] = base.string->units[index];
            *out = (js_value){.kind = SB_SCRIPT_STRING, .string = unit};
        }
        return true;
    }
    if (base.kind == SB_SCRIPT_OBJECT && base.object->host_id && p->host.read_index) {
        if (!js_normalize_computed_key(p, offset, key, &converted)) return false;
        js_string *str = converted.string;
        if (p->host.node_list && p->host.node_list(base) &&
            array_method_key(str) == JS_INTRINSIC_ARRAY_FOR_EACH) {
            *out = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = JS_INTRINSIC_FUNCTION,
                              .method = JS_INTRINSIC_NODELIST_FOR_EACH, .instance = JS_INTRINSIC_NODELIST_FOR_EACH};
            if (bind_method) { out->object_receiver = true; out->object = base.object; }
            js_release(p, converted);
            return true;
        }
        bool handled = false;
        if (p->host.read_key) {
            bool ok = p->host.read_key(p, offset, base.object->host_id, str, out, &handled);
            if (!ok || handled) { js_release(p, converted); return ok; }
        }
        uint32_t index = 0;
        bool valid = str->length && (str->length == 1 || str->units[0] != '0');
        for (size_t i = 0; valid && i < str->length; ++i) {
            uint16_t c = str->units[i];
            if (c < '0' || c > '9' || index > (UINT32_MAX - (c - '0')) / 10)
                valid = false;
            else index = index * 10 + (c - '0');
        }
        valid = valid && index != UINT32_MAX;
        js_release(p, converted);
        if (valid) return p->host.read_index(p, offset, base.object->host_id, base, index, out);
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported computed property receiver");
    }
    if (!computed_key(p, offset, base, key, &converted)) return false;
    if (base.object->array && array_length_key(converted.string)) {
        js_release(p, converted);
        *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = base.object->array_length};
        return true;
    }
    property *field;
    bool ok = lookup_computed(p, converted.string, offset, base, &field);
    if (ok) {
        unsigned method = !field && base.object->array ? array_method_key(converted.string) : 0;
        *out = field ? js_retain(field->value) : method ? array_method_value(method, base, bind_method) :
               (js_value){.kind = SB_SCRIPT_UNDEFINED};
    }
    js_release(p, converted);
    return ok;
}

bool js_iteration_next(program *p, js_value source, uint32_t *index,
                       size_t offset, bool *has, js_value *out) {
    if (source.kind == SB_SCRIPT_STRING) {
        const js_string *text = source.string;
        if (text->length > UINT32_MAX)
            return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "string too long to iterate");
        *has = *index < text->length;
        if (!*has) return true;
        uint16_t units[2] = {text->units[*index], 0};
        size_t count = 1;
        if (units[0] >= 0xd800 && units[0] <= 0xdbff && (size_t)*index + 1 < text->length) {
            uint16_t next = text->units[(size_t)*index + 1];
            if (next >= 0xdc00 && next <= 0xdfff) { units[1] = next; count = 2; }
        }
        js_string *value = js_create_string(p, count, offset);
        if (!value) return false;
        memcpy(value->units, units, count * sizeof(*units));
        *index += (uint32_t)count;
        *out = (js_value){.kind = SB_SCRIPT_STRING, .string = value};
        return true;
    }
    if (js_is_array(source)) {
        *has = *index < source.object->array_length;
        if (!*has) return true;
        js_value key = {.kind = SB_SCRIPT_NUMBER, .number = *index};
        if (!js_read_computed(p, offset, source, key, false, out)) return false;
        ++*index;
        return true;
    }
    size_t id = js_host_id(source);
    if (!id || !p->host.iterable_length || !p->host.read_index)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported iterable");
    uint32_t length;
    if (!p->host.iterable_length(p, source, offset, &length)) return false;
    *has = *index < length;
    if (!*has) return true;
    if (!p->host.read_index(p, offset, id, source, *index, out)) return false;
    ++*index;
    return true;
}

bool js_write_computed(program *p, size_t offset, js_value base, js_value key, js_value value) {
    js_value converted;
    if (base.kind == SB_SCRIPT_OBJECT && base.object && base.object->host_id && p->host.write_key) {
        if (!js_normalize_computed_key(p, offset, key, &converted)) return false;
        bool handled = false;
        bool ok = p->host.write_key(p, offset, base.object->host_id, converted.string, value, &handled);
        js_release(p, converted);
        if (!ok || handled) return ok;
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported computed property receiver");
    }
    if (!computed_key(p, offset, base, key, &converted)) return false;
    if (base.object->array && array_length_key(converted.string)) {
        js_release(p, converted);
        return set_array_length(p, base.object, value, offset);
    }
    uint32_t index = 0;
    bool indexed = base.object->array && array_index(converted.string->units, converted.string->length, &index);
    property *field;
    if (!lookup_computed(p, converted.string, offset, base, &field)) {
        js_release(p, converted);
        return false;
    }
    if (!field) {
        field = js_reserve(p, 1, sizeof(*field), offset);
        if (!field) { js_release(p, converted); return false; }
        field->dynamic_key = converted.string;
        field->length = converted.string->length;
        field->next = base.object->fields;
        base.object->fields = field;
        /* Transfer the key's owned reference to the new property. */
    } else {
        js_release(p, converted);
        js_release(p, field->value);
    }
    field->value = js_retain(value);
    if (indexed && index >= base.object->array_length) base.object->array_length = index + 1;
    return true;
}

/* Equality is strict except that includes considers NaN equal to NaN. */
static bool array_search_equal(program *p, js_value left, js_value right, bool same_zero,
                               size_t offset, bool *equal) {
    if (left.kind == SB_SCRIPT_STRING && right.kind == SB_SCRIPT_STRING) {
        if (left.string->length != right.string->length) { *equal = false; return true; }
        for (size_t i = 0; i < left.string->length; ++i) {
            if (!(i % 64) && !js_step(&p->s, offset)) return false;
            if (left.string->units[i] != right.string->units[i]) { *equal = false; return true; }
        }
        *equal = true; return true;
    }
    if (same_zero && left.kind == SB_SCRIPT_NUMBER && right.kind == SB_SCRIPT_NUMBER &&
        isnan(left.number) && isnan(right.number)) { *equal = true; return true; }
    *equal = js_binary(JS_EQ, left, right).number != 0;
    return true;
}
static bool array_search(program *p, js_object *object, unsigned method, const js_value *args,
                         size_t argc, size_t offset, js_value *out) {
    bool includes = method == JS_INTRINSIC_ARRAY_INCLUDES;
    *out = includes ? (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = 0} :
                      (js_value){.kind = SB_SCRIPT_NUMBER, .number = -1};
    uint32_t length = object->array_length;
    if (!length) return true;
    double from = 0;
    if (argc > 1) {
        switch (args[1].kind) {
            case SB_SCRIPT_NUMBER: from = args[1].number; break;
            case SB_SCRIPT_BOOLEAN: from = args[1].number != 0; break;
            case SB_SCRIPT_NULL: case SB_SCRIPT_UNDEFINED: break;
            case SB_SCRIPT_STRING:
                if (!js_string_number(p, args[1].string, offset, &from)) return false;
                break;
            default: return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported index conversion");
        }
    }
    if (isnan(from)) from = 0;
    else if (isinf(from)) { if (from > 0) return true; from = 0; }
    else from = trunc(from);
    if (from >= length) return true;
    if (from < 0) { from += length; if (from < 0) from = 0; }
    uint32_t start = (uint32_t)from;
    js_value search = argc ? args[0] : (js_value){.kind = SB_SCRIPT_UNDEFINED};
    for (uint32_t i = start; i < length; ++i) {
        if (!js_step(&p->s, offset)) return false;
        const property *found = NULL;
        for (const property *f = object->fields; f; f = f->next) {
            if (!js_step(&p->s, offset)) return false;
            uint32_t index;
            if (stored_array_index(p, f, &index) && index == i) { found = f; break; }
        }
        if (!found && !includes) continue;
        js_value value = found ? found->value : (js_value){.kind = SB_SCRIPT_UNDEFINED};
        bool equal;
        if (!array_search_equal(p, search, value, includes, offset, &equal)) return false;
        if (equal) {
            *out = includes ? (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = 1} :
                              (js_value){.kind = SB_SCRIPT_NUMBER, .number = i};
            return true;
        }
    }
    return true;
}

/* Unlike includes, lastIndexOf skips holes and uses strict equality. */
static bool array_last_index(program *p, const js_object *object, const js_value *args,
                             size_t argc, size_t offset, js_value *out) {
    *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = -1};
    uint32_t length = object->array_length;
    if (!length) return true;
    double from = (double)length - 1;
    if (argc > 1) {
        from = 0;
        switch (args[1].kind) {
            case SB_SCRIPT_NUMBER: from = args[1].number; break;
            case SB_SCRIPT_BOOLEAN: from = args[1].number != 0; break;
            case SB_SCRIPT_NULL: case SB_SCRIPT_UNDEFINED: break;
            case SB_SCRIPT_STRING:
                if (!js_string_number(p, args[1].string, offset, &from)) return false;
                break;
            default: return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported index conversion");
        }
    }
    if (isnan(from)) from = 0;
    else if (isinf(from)) { if (from < 0) return true; from = (double)length - 1; }
    else from = trunc(from);
    if (from >= length) from = (double)length - 1;
    if (from < 0) { from += length; if (from < 0) return true; }
    uint32_t index = (uint32_t)from;
    js_value search = argc ? args[0] : (js_value){.kind = SB_SCRIPT_UNDEFINED};
    for (;;) {
        if (!js_step(&p->s, offset)) return false;
        for (const property *f = object->fields; f; f = f->next) {
            if (!js_step(&p->s, offset)) return false;
            uint32_t candidate;
            if (!stored_array_index(p, f, &candidate) || candidate != index) continue;
            bool equal;
            if (!array_search_equal(p, search, f->value, false, offset, &equal)) return false;
            if (equal) *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = index};
            break;
        }
        if (out->number >= 0 || !index) return true;
        --index;
    }
}

static bool slice_index(program *p, js_value value, uint32_t length, size_t offset, uint32_t *out) {
    double n = 0;
    switch (value.kind) {
        case SB_SCRIPT_NUMBER: n = value.number; break;
        case SB_SCRIPT_BOOLEAN: n = value.number != 0; break;
        case SB_SCRIPT_NULL: case SB_SCRIPT_UNDEFINED: break;
        case SB_SCRIPT_STRING:
            if (!js_string_number(p, value.string, offset, &n)) return false;
            break;
        default: return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported index conversion");
    }
    if (isnan(n)) n = 0;
    else if (isfinite(n)) n = trunc(n);
    if (n < 0) { n += length; if (n < 0) n = 0; }
    if (n > length) n = length;
    *out = (uint32_t)n;
    return true;
}

/* No indexed accessors or prototypes exist in this subset, so visiting only
 * stored indices preserves holes while avoiding a walk over sparse length. */
static bool array_slice(program *p, js_object *source, const js_value *args, size_t argc,
                        size_t offset, js_value *out) {
    uint32_t length = source->array_length, start = 0, end = length;
    if (argc && !slice_index(p, args[0], length, offset, &start)) return false;
    if (argc > 1 && args[1].kind != SB_SCRIPT_UNDEFINED &&
        !slice_index(p, args[1], length, offset, &end)) return false;
    if (end < start) end = start;
    js_value copy;
    if (!js_new_array(p, offset, &copy)) return false;
    frame root = {.caller = p->active, .stack = &copy, .top = 1};
    p->active = &root;
    bool ok = true;
    for (const property *field = source->fields; field && ok; field = field->next) {
        if (!js_step(&p->s, offset)) { ok = false; break; }
        uint32_t index;
        if (!stored_array_index(p, field, &index) || index < start || index >= end) continue;
        js_value key = {.kind = SB_SCRIPT_NUMBER, .number = index - start};
        ok = js_write_computed(p, offset, copy, key, field->value);
    }
    if (ok) ok = js_array_literal_length(p, copy, end - start, offset);
    p->active = root.caller;
    if (ok) *out = copy;
    return ok;
}

static bool join_append(program *p, const js_string *source, js_string *target,
                        size_t *used, size_t offset) {
    if (source->length > SIZE_MAX - *used ||
        (target && (*used > target->length || source->length > target->length - *used)))
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "joined string too long");
    for (size_t i = 0; i < source->length;) {
        if (!js_step(&p->s, offset)) return false;
        size_t count = source->length - i;
        if (count > 64) count = 64;
        if (target) memcpy(target->units + *used + i, source->units + i, count * sizeof(uint16_t));
        i += count;
    }
    *used += source->length;
    return true;
}

/* Null, undefined, and holes produce empty fields. Only the runtime's
 * existing primitive string conversions are supported. */
static bool join_pass(program *p, const js_object *object, const js_string *separator,
                      js_string *target, size_t offset, size_t *used) {
    *used = 0;
    for (uint32_t i = 0; i < object->array_length; ++i) {
        if (!js_step(&p->s, offset)) return false;
        if (i && !join_append(p, separator, target, used, offset)) return false;
        const property *found = NULL;
        for (const property *field = object->fields; field; field = field->next) {
            if (!js_step(&p->s, offset)) return false;
            uint32_t index;
            if (stored_array_index(p, field, &index) && index == i) { found = field; break; }
        }
        if (!found || found->value.kind == SB_SCRIPT_NULL || found->value.kind == SB_SCRIPT_UNDEFINED) continue;
        js_value text;
        if (!js_property_key(p, found->value, offset, &text)) return false;
        bool ok = join_append(p, text.string, target, used, offset);
        js_release(p, text);
        if (!ok) return false;
    }
    return true;
}
static bool array_join(program *p, const js_object *object, const js_value *args, size_t argc,
                       size_t offset, js_value *out) {
    js_value separator;
    if (!argc || args[0].kind == SB_SCRIPT_UNDEFINED) {
        if (!js_ascii_string(p, ",", offset, &separator)) return false;
    } else if (!js_property_key(p, args[0], offset, &separator)) return false;
    size_t length;
    bool ok = join_pass(p, object, separator.string, NULL, offset, &length);
    if (!ok) { js_release(p, separator); return false; }
    js_string *string = js_create_string(p, length, offset);
    if (!string) { js_release(p, separator); return false; }
    js_value value = {.kind = SB_SCRIPT_STRING, .string = string};
    size_t copied;
    ok = join_pass(p, object, separator.string, string, offset, &copied);
    js_release(p, separator);
    if (!ok) { js_release(p, value); return false; }
    if (copied != length) {
        js_release(p, value);
        return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "joined string changed during copy");
    }
    *out = value;
    return true;
}

static bool array_at(program *p, const js_object *object, const js_value *args, size_t argc,
                     size_t offset, js_value *out) {
    double index = 0;
    if (argc) {
        switch (args[0].kind) {
            case SB_SCRIPT_NUMBER: index = args[0].number; break;
            case SB_SCRIPT_BOOLEAN: index = args[0].number != 0; break;
            case SB_SCRIPT_NULL: case SB_SCRIPT_UNDEFINED: break;
            case SB_SCRIPT_STRING:
                if (!js_string_number(p, args[0].string, offset, &index)) return false;
                break;
            default: return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported index conversion");
        }
    }
    *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
    if (isnan(index)) index = 0;
    else if (isinf(index)) return true;
    else index = trunc(index);
    if (index < 0) index += object->array_length;
    if (index < 0 || index >= object->array_length) return true;
    uint32_t wanted = (uint32_t)index;
    for (const property *field = object->fields; field; field = field->next) {
        if (!js_step(&p->s, offset)) return false;
        uint32_t found;
        if (stored_array_index(p, field, &found) && found == wanted) {
            *out = js_retain(field->value); return true;
        }
    }
    return true;
}

typedef struct { property *field; js_value key; } reverse_entry;

/* Only stored indices move. Prepare every replacement key before modifying
 * the array, so a work, cancellation, or allocation failure is atomic. */
static bool array_reverse(program *p, js_value array, size_t offset, js_value *out) {
    js_object *object = array.object;
    uint32_t length = object->array_length;
    size_t count = 0;
    for (property *field = object->fields; field; field = field->next) {
        if (!js_step(&p->s, offset)) return false;
        uint32_t index;
        if (stored_array_index(p, field, &index) && index < length && index != length - 1 - index) {
            if (count == SIZE_MAX) return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "too many array entries");
            ++count;
        }
    }
    if (!count) { *out = array; return true; }
    reverse_entry *entries = js_reserve(p, count, sizeof(*entries), offset);
    if (!entries) return false;
    size_t used = 0; bool ok = true;
    for (property *field = object->fields; field; field = field->next) {
        if (!js_step(&p->s, offset)) { ok = false; break; }
        uint32_t index;
        if (!stored_array_index(p, field, &index) || index >= length || index == length - 1 - index) continue;
        js_value number = {.kind = SB_SCRIPT_NUMBER, .number = length - 1 - index};
        js_value key;
        if (!js_property_key(p, number, offset, &key)) { ok = false; break; }
        entries[used++] = (reverse_entry){.field = field, .key = key};
    }
    if (ok) {
        for (size_t i = 0; i < used; ++i) {
            property *field = entries[i].field;
            if (field->dynamic_key)
                js_release(p, (js_value){.kind = SB_SCRIPT_STRING, .string = field->dynamic_key});
            field->dynamic_key = entries[i].key.string;
            field->static_key = NULL;
            field->length = entries[i].key.string->length;
        }
        *out = array;
    } else for (size_t i = 0; i < used; ++i) js_release(p, entries[i].key);
    p->live_bytes -= count * sizeof(*entries);
    free(entries);
    return ok;
}

/* Copy only stored indices; holes are represented by the final length. */
static bool concat_array(program *p, js_value result, const js_object *source,
                         uint32_t base, size_t offset) {
    for (const property *field = source->fields; field; field = field->next) {
        if (!js_step(&p->s, offset)) return false;
        uint32_t index;
        if (!stored_array_index(p, field, &index) || index >= source->array_length) continue;
        js_value key = {.kind = SB_SCRIPT_NUMBER, .number = (double)base + index};
        if (!js_write_computed(p, offset, result, key, field->value)) return false;
    }
    return true;
}
static bool array_concat(program *p, js_value source, const js_value *args, size_t argc,
                         size_t offset, js_value *out) {
    uint64_t total = source.object->array_length;
    for (size_t i = 0; i < argc; ++i) {
        if (!js_step(&p->s, offset)) return false;
        total += js_is_array(args[i]) ? args[i].object->array_length : 1;
        if (total > UINT32_MAX)
            return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "array length exceeded");
    }
    js_value result;
    if (!js_new_array(p, offset, &result)) return false;
    frame root = {.caller = p->active, .stack = &result, .top = 1};
    p->active = &root;
    bool ok = concat_array(p, result, source.object, 0, offset);
    uint32_t base = source.object->array_length;
    for (size_t i = 0; i < argc && ok; ++i) {
        if (!js_step(&p->s, offset)) { ok = false; break; }
        if (js_is_array(args[i])) {
            ok = concat_array(p, result, args[i].object, base, offset);
            base += args[i].object->array_length;
        } else {
            js_value key = {.kind = SB_SCRIPT_NUMBER, .number = base++};
            ok = js_write_computed(p, offset, result, key, args[i]);
        }
    }
    if (ok) ok = js_array_literal_length(p, result, (size_t)total, offset);
    p->active = root.caller;
    if (ok) *out = result;
    return ok;
}

/* Fill materializes holes and may partially mutate on interruption, just as
 * other script writes survive an error. Each indexed write is budgeted. */
static bool array_fill(program *p, js_value array, const js_value *args, size_t argc,
                       size_t offset, js_value *out) {
    uint32_t length = array.object->array_length, start = 0, end = length;
    if (argc > 1 && !slice_index(p, args[1], length, offset, &start)) return false;
    if (argc > 2 && args[2].kind != SB_SCRIPT_UNDEFINED &&
        !slice_index(p, args[2], length, offset, &end)) return false;
    js_value value = argc ? args[0] : (js_value){.kind = SB_SCRIPT_UNDEFINED};
    for (uint32_t i = start; i < end; ++i) {
        if (!js_step(&p->s, offset)) return false;
        js_value key = {.kind = SB_SCRIPT_NUMBER, .number = i};
        if (!js_write_computed(p, offset, array, key, value)) return false;
    }
    *out = array;
    return true;
}

/* Both copying forms read through holes and create every output property.
 * Root the partial destination and current value across allocations. */
static bool array_copy_change(program *p, js_value array, unsigned method, const js_value *args,
                              size_t argc, size_t offset, js_value *out) {
    uint32_t length = array.object->array_length;
    uint32_t replace = 0;
    if (method == JS_INTRINSIC_ARRAY_WITH) {
        double index = 0;
        if (argc) {
            switch (args[0].kind) {
                case SB_SCRIPT_NUMBER: index = args[0].number; break;
                case SB_SCRIPT_BOOLEAN: index = args[0].number != 0; break;
                case SB_SCRIPT_NULL: case SB_SCRIPT_UNDEFINED: break;
                case SB_SCRIPT_STRING:
                    if (!js_string_number(p, args[0].string, offset, &index)) return false;
                    break;
                default: return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported index conversion");
            }
        }
        if (isnan(index)) index = 0;
        else if (isfinite(index)) index = trunc(index);
        if (index < 0) index += (double)length;
        if (!isfinite(index) || index < 0 || index >= (double)length)
            return js_raise(&p->s, SB_SCRIPT_RANGE, offset, "array index out of range");
        replace = (uint32_t)index;
    }
    js_value roots[2] = {{0}, {0}};
    if (!js_new_array(p, offset, &roots[0])) return false;
    frame root = {.caller = p->active, .stack = roots, .top = 2};
    p->active = &root;
    bool ok = true;
    for (uint32_t i = 0; i < length; ++i) {
        if (!js_step(&p->s, offset)) { ok = false; break; }
        js_value from = {.kind = SB_SCRIPT_NUMBER,
                         .number = method == JS_INTRINSIC_ARRAY_TO_REVERSED ? length - i - 1 : i};
        js_value to = {.kind = SB_SCRIPT_NUMBER, .number = i};
        if (method == JS_INTRINSIC_ARRAY_WITH && i == replace)
            roots[1] = argc > 1 ? js_retain(args[1]) : (js_value){.kind = SB_SCRIPT_UNDEFINED};
        else if (!js_read_computed(p, offset, array, from, false, &roots[1])) { ok = false; break; }
        ok = js_write_computed(p, offset, roots[0], to, roots[1]);
        js_release(p, roots[1]);
        roots[1] = (js_value){0};
        if (!ok) break;
    }
    p->active = root.caller;
    if (ok) *out = roots[0];
    return ok;
}

/* Unlike a relative start index, a negative skip count clamps to zero. */
static bool array_skip_count(program *p, js_value value, uint32_t maximum, size_t offset, uint32_t *out) {
    double count = 0;
    switch (value.kind) {
        case SB_SCRIPT_NUMBER: count = value.number; break;
        case SB_SCRIPT_BOOLEAN: count = value.number != 0; break;
        case SB_SCRIPT_NULL: case SB_SCRIPT_UNDEFINED: break;
        case SB_SCRIPT_STRING:
            if (!js_string_number(p, value.string, offset, &count)) return false;
            break;
        default: return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported skip conversion");
    }
    if (isnan(count) || count < 0) count = 0;
    else if (count > maximum) count = maximum;
    else count = trunc(count);
    *out = (uint32_t)count;
    return true;
}

typedef struct { uint32_t start, skip, inserted, length; } splice_plan;
static bool plan_splice(program *p, uint32_t length, const js_value *args, size_t argc,
                        size_t offset, splice_plan *plan) {
    *plan = (splice_plan){0};
    if (argc && !slice_index(p, args[0], length, offset, &plan->start)) return false;
    if (argc == 1) plan->skip = length - plan->start;
    else if (argc > 1 && !array_skip_count(p, args[1], length - plan->start, offset, &plan->skip)) return false;
    size_t insertion_count = argc > 2 ? argc - 2 : 0;
    if (insertion_count > (size_t)UINT32_MAX - (length - plan->skip))
        return js_raise(&p->s, SB_SCRIPT_RANGE, offset, "array length exceeded");
    plan->inserted = (uint32_t)insertion_count;
    plan->length = length - plan->skip + plan->inserted;
    return true;
}

/* The copying form materializes holes as undefined, including when no
 * arguments are given. Source and insertion arguments stay in the caller. */
static bool array_to_spliced(program *p, js_value array, const js_value *args, size_t argc,
                             size_t offset, js_value *out) {
    splice_plan plan;
    if (!plan_splice(p, array.object->array_length, args, argc, offset, &plan)) return false;
    uint32_t start = plan.start, skip = plan.skip, inserted = plan.inserted, result_length = plan.length;
    js_value roots[2] = {{0}, {0}};
    if (!js_new_array(p, offset, &roots[0])) return false;
    frame root = {.caller = p->active, .stack = roots, .top = 2};
    p->active = &root;
    bool ok = true;
    for (uint32_t i = 0; i < result_length; ++i) {
        if (!js_step(&p->s, offset)) { ok = false; break; }
        if (i >= start && i - start < inserted)
            roots[1] = js_retain(args[2 + (i - start)]);
        else {
            uint32_t source = i < start ? i : i - inserted + skip;
            js_value from = {.kind = SB_SCRIPT_NUMBER, .number = source};
            if (!js_read_computed(p, offset, array, from, false, &roots[1])) { ok = false; break; }
        }
        js_value to = {.kind = SB_SCRIPT_NUMBER, .number = i};
        ok = js_write_computed(p, offset, roots[0], to, roots[1]);
        js_release(p, roots[1]);
        roots[1] = (js_value){0};
        if (!ok) break;
    }
    p->active = root.caller;
    if (ok) *out = roots[0];
    return ok;
}

static bool array_delete_slot(program *p, js_object *object, uint32_t at, size_t offset) {
    property **link = &object->fields;
    while (*link) {
        uint32_t index;
        if (!js_step(&p->s, offset)) return false;
        if (stored_array_index(p, *link, &index) && index == at) {
            property *removed = *link; *link = removed->next; release_field(p, removed); break;
        }
        link = &(*link)->next;
    }
    return true;
}

/* Copy in the direction that preserves overlapping sources. Holes delete the
 * destination; completed writes survive cancellation like other JS writes. */
static bool array_copy_slots(program *p, js_value array, uint32_t from, uint32_t to,
                             uint32_t count, bool backward, size_t offset) {
    for (uint32_t i = 0; i < count; ++i) {
        if (!js_step(&p->s, offset)) return false;
        property *source = NULL;
        for (property *field = array.object->fields; field; field = field->next) {
            uint32_t index;
            if (!js_step(&p->s, offset)) return false;
            if (stored_array_index(p, field, &index) && index == from) { source = field; break; }
        }
        if (source) {
            js_value value = js_retain(source->value);
            frame root = {.caller = p->active, .stack = &value, .top = 1};
            p->active = &root;
            js_value key = {.kind = SB_SCRIPT_NUMBER, .number = to};
            bool ok = js_write_computed(p, offset, array, key, value);
            p->active = root.caller;
            js_release(p, value);
            if (!ok) return false;
        } else {
            if (!array_delete_slot(p, array.object, to, offset)) return false;
        }
        if (i + 1 < count) {
            if (backward) { --from; --to; } else { ++from; ++to; }
        }
    }
    return true;
}

/* The removed array preserves holes. The original is then changed in spec
 * order; completed ordinary writes survive a resource interruption. */
static bool array_splice(program *p, js_value array, const js_value *args, size_t argc,
                         size_t offset, js_value *out) {
    uint32_t length = array.object->array_length;
    splice_plan plan;
    if (!plan_splice(p, length, args, argc, offset, &plan)) return false;
    js_value removed;
    if (plan.skip) {
        js_value bounds[] = {{.kind = SB_SCRIPT_NUMBER, .number = plan.start},
                             {.kind = SB_SCRIPT_NUMBER, .number = plan.start + plan.skip}};
        if (!array_slice(p, array.object, bounds, 2, offset, &removed)) return false;
    } else if (!js_new_array(p, offset, &removed)) return false;
    frame root = {.caller = p->active, .stack = &removed, .top = 1};
    p->active = &root;
    bool ok = true;
    uint32_t tail = length - plan.start - plan.skip;
    if (plan.inserted < plan.skip) {
        if (tail) ok = array_copy_slots(p, array, plan.start + plan.skip, plan.start + plan.inserted,
                                       tail, false, offset);
        for (uint32_t k = length; ok && k > plan.length; --k) {
            if (!js_step(&p->s, offset) || !array_delete_slot(p, array.object, k - 1, offset)) ok = false;
        }
    } else if (plan.inserted > plan.skip && tail) {
        ok = array_copy_slots(p, array, length - 1, plan.length - 1, tail, true, offset);
    }
    for (uint32_t i = 0; ok && i < plan.inserted; ++i) {
        if (!js_step(&p->s, offset)) { ok = false; break; }
        js_value key = {.kind = SB_SCRIPT_NUMBER, .number = plan.start + i};
        ok = js_write_computed(p, offset, array, key, args[2 + i]);
    }
    if (ok) {
        js_value new_length = {.kind = SB_SCRIPT_NUMBER, .number = plan.length};
        ok = set_array_length(p, array.object, new_length, offset);
    }
    p->active = root.caller;
    if (ok) *out = removed;
    return ok;
}

static bool array_copy_within(program *p, js_value array, const js_value *args, size_t argc,
                              size_t offset, js_value *out) {
    uint32_t length = array.object->array_length, to = 0, from = 0, end = length;
    if (argc && !slice_index(p, args[0], length, offset, &to)) return false;
    if (argc > 1 && !slice_index(p, args[1], length, offset, &from)) return false;
    if (argc > 2 && args[2].kind != SB_SCRIPT_UNDEFINED &&
        !slice_index(p, args[2], length, offset, &end)) return false;
    uint32_t count = end > from ? end - from : 0;
    if (count > length - to) count = length - to;
    bool backward = from < to && to - from < count;
    if (backward) { from += count - 1; to += count - 1; }
    if (!array_copy_slots(p, array, from, to, count, backward, offset)) return false;
    *out = array;
    return true;
}

/* Keep the removed value rooted while moving the remaining properties and
 * shrinking the array. Holes are preserved by the shared copy operation. */
static bool array_shift(program *p, js_value array, size_t offset, js_value *out) {
    uint32_t length = array.object->array_length;
    if (!length) { *out = (js_value){.kind = SB_SCRIPT_UNDEFINED}; return true; }
    js_value first, zero = {.kind = SB_SCRIPT_NUMBER, .number = 0};
    if (!js_read_computed(p, offset, array, zero, false, &first)) return false;
    frame root = {.caller = p->active, .stack = &first, .top = 1};
    p->active = &root;
    js_value args[] = {zero, {.kind = SB_SCRIPT_NUMBER, .number = 1}};
    js_value ignored;
    bool ok = array_copy_within(p, array, args, 2, offset, &ignored);
    if (ok) {
        js_value new_length = {.kind = SB_SCRIPT_NUMBER, .number = length - 1};
        ok = set_array_length(p, array.object, new_length, offset);
    }
    p->active = root.caller;
    if (!ok) { js_release(p, first); return false; }
    *out = first;
    return true;
}

/* Reject lengths outside this runtime's actual-array range before starting a
 * potentially enormous move. Normal moves grow length as writes occur. */
static bool array_unshift(program *p, js_value array, const js_value *args, size_t argc,
                          size_t offset, js_value *out) {
    uint32_t length = array.object->array_length;
    if (argc > (size_t)UINT32_MAX - length)
        return js_raise(&p->s, SB_SCRIPT_RANGE, offset, "array length exceeded");
    uint32_t added = (uint32_t)argc, result = length + added;
    if (added && length && !array_copy_slots(p, array, length - 1, result - 1,
                                             length, true, offset)) return false;
    for (uint32_t i = 0; i < added; ++i) {
        if (!js_step(&p->s, offset)) return false;
        js_value key = {.kind = SB_SCRIPT_NUMBER, .number = i};
        if (!js_write_computed(p, offset, array, key, args[i])) return false;
    }
    js_value new_length = {.kind = SB_SCRIPT_NUMBER, .number = result};
    if (!set_array_length(p, array.object, new_length, offset)) return false;
    *out = new_length;
    return true;
}

typedef struct { js_value value, text; } sort_entry;

/* Lazy string conversion keeps singleton objects and undefined values usable;
 * no supported conversion invokes script or changes the input. */
static bool sort_compare(program *p, sort_entry *a, sort_entry *b, size_t offset, int *order) {
    if (!js_step(&p->s, offset)) return false;
    if (a->value.kind == SB_SCRIPT_UNDEFINED || b->value.kind == SB_SCRIPT_UNDEFINED) {
        *order = (a->value.kind == SB_SCRIPT_UNDEFINED) - (b->value.kind == SB_SCRIPT_UNDEFINED);
        return true;
    }
    if (a->text.kind != SB_SCRIPT_STRING && !js_property_key(p, a->value, offset, &a->text)) return false;
    if (b->text.kind != SB_SCRIPT_STRING && !js_property_key(p, b->value, offset, &b->text)) return false;
    const js_string *left = a->text.string, *right = b->text.string;
    size_t length = left->length < right->length ? left->length : right->length;
    for (size_t i = 0; i < length; ++i) {
        if (!(i % 64) && !js_step(&p->s, offset)) return false;
        if (left->units[i] != right->units[i]) {
            *order = left->units[i] < right->units[i] ? -1 : 1;
            return true;
        }
    }
    *order = (left->length > right->length) - (left->length < right->length);
    return true;
}

static bool array_sort(program *p, js_value array, bool copy, const js_value *args, size_t argc,
                       size_t offset, js_value *out) {
    if (argc && args[0].kind != SB_SCRIPT_UNDEFINED)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported sort comparator");
    uint32_t length = array.object->array_length;
    if (!copy && length <= 1) { *out = array; return true; }
    js_value result = array;
    if (copy && !js_new_array(p, offset, &result)) return false;
    frame root = {.caller = p->active, .stack = &result, .top = 1};
    p->active = &root;
    sort_entry *entries = NULL;
    js_value *values = NULL;
    frame values_root = {.caller = &root};
    size_t used = 0;
    bool ok = true;
    if (length) {
        entries = js_reserve(p, length, sizeof(*entries), offset);
        if (!entries) ok = false;
        if (ok && !copy) {
            values = js_reserve(p, length, sizeof(*values), offset);
            if (!values) ok = false;
            else { values_root.stack = values; p->active = &values_root; }
        }
    }
    for (uint32_t i = 0; ok && i < length; ++i) {
        if (!js_step(&p->s, offset)) { ok = false; break; }
        property *found = NULL;
        for (property *field = array.object->fields; field; field = field->next) {
            uint32_t index;
            if (!js_step(&p->s, offset)) { ok = false; break; }
            if (stored_array_index(p, field, &index) && index == i) { found = field; break; }
        }
        if (!ok) break;
        if (found || copy) {
            entries[used].value = found ? js_retain(found->value) : (js_value){.kind = SB_SCRIPT_UNDEFINED};
            if (values) { values[used] = entries[used].value; values_root.top = used + 1; }
            ++used;
        }
    }
    /* Adjacent swaps make stability and cleanup on interruption explicit. */
    for (size_t i = 1; ok && i < used; ++i) {
        for (size_t j = i; ok && j; --j) {
            int order;
            if (!sort_compare(p, &entries[j - 1], &entries[j], offset, &order)) { ok = false; break; }
            if (order <= 0) break;
            sort_entry tmp = entries[j - 1]; entries[j - 1] = entries[j]; entries[j] = tmp;
        }
    }
    for (size_t i = 0; ok && i < used; ++i) {
        if (!js_step(&p->s, offset)) { ok = false; break; }
        js_value key = {.kind = SB_SCRIPT_NUMBER, .number = i};
        if (!js_write_computed(p, offset, result, key, entries[i].value)) ok = false;
    }
    /* sort skips holes on read, then deletes the unused tail in index order.
     * A resource interruption preserves writes/deletes already completed. */
    for (size_t i = used; ok && !copy && i < length; ++i) {
        if (!js_step(&p->s, offset) || !array_delete_slot(p, array.object, (uint32_t)i, offset)) ok = false;
    }
    if (entries) {
        for (size_t i = 0; i < used; ++i) {
            js_release(p, entries[i].value);
            js_release(p, entries[i].text);
        }
        p->live_bytes -= (size_t)length * sizeof(*entries);
        free(entries);
    }
    if (values) {
        p->live_bytes -= (size_t)length * sizeof(*values);
        free(values);
    }
    p->active = root.caller;
    if (ok) *out = result;
    return ok;
}

typedef struct { js_object *array; uint32_t index, length; double depth; } flat_walk;

/* No accessors or callbacks can mutate these actual arrays during traversal,
 * so every stacked array remains reachable from the rooted original. */
static bool array_flat(program *p, js_value array, const js_value *args, size_t argc,
                       size_t offset, js_value *out) {
    double depth = 1;
    if (argc && args[0].kind != SB_SCRIPT_UNDEFINED) {
        switch (args[0].kind) {
            case SB_SCRIPT_NUMBER: depth = args[0].number; break;
            case SB_SCRIPT_BOOLEAN: depth = args[0].number != 0; break;
            case SB_SCRIPT_NULL: depth = 0; break;
            case SB_SCRIPT_STRING:
                if (!js_string_number(p, args[0].string, offset, &depth)) return false;
                break;
            default: return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported depth conversion");
        }
        if (isnan(depth) || depth < 0) depth = 0;
        else if (isfinite(depth)) depth = trunc(depth);
    }
    js_value roots[2] = {{0}, {0}};
    if (!js_new_array(p, offset, &roots[0])) return false;
    frame root = {.caller = p->active, .stack = roots, .top = 2};
    p->active = &root;
    flat_walk *stack = NULL;
    size_t capacity = 0, top = 0;
    uint32_t written = 0;
    bool ok = true;
    for (;;) {
        /* A NULL stack represents the first pending frame. Grow before use;
         * allocations may collect, with the original and result still rooted. */
        if (!capacity) {
            capacity = 8;
            stack = js_reserve(p, capacity, sizeof(*stack), offset);
            if (!stack) { capacity = 0; ok = false; break; }
            stack[top++] = (flat_walk){array.object, 0, array.object->array_length, depth};
        }
        if (!top) break;
        if (!js_step(&p->s, offset)) { ok = false; break; }
        flat_walk *current = &stack[top-1];
        if (current->index >= current->length) { --top; continue; }
        uint32_t wanted = current->index++;
        property *found = NULL;
        for (property *field = current->array->fields; field; field = field->next) {
            uint32_t index;
            if (!js_step(&p->s, offset)) { ok = false; break; }
            if (stored_array_index(p, field, &index) && index == wanted) { found = field; break; }
        }
        if (!ok) break;
        if (!found) continue;
        roots[1] = js_retain(found->value);
        if (current->depth > 0 && js_is_array(roots[1])) {
            js_object *child = roots[1].object;
            double child_depth = isinf(current->depth) ? current->depth : current->depth - 1;
            if (top == capacity) {
                if (capacity > SIZE_MAX / 2 || capacity * 2 > SIZE_MAX / sizeof(*stack)) {
                    ok = js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "flatten stack too large");
                } else {
                    size_t next = capacity * 2;
                    flat_walk *grown = js_reserve(p, next, sizeof(*grown), offset);
                    if (!grown) ok = false;
                    else {
                        memcpy(grown, stack, capacity * sizeof(*stack));
                        p->live_bytes -= capacity * sizeof(*stack);
                        free(stack); stack = grown; capacity = next;
                    }
                }
            }
            if (ok) stack[top++] = (flat_walk){child, 0, child->array_length, child_depth};
        } else if (written == UINT32_MAX) {
            ok = js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "flattened array too large");
        } else {
            js_value key = {.kind = SB_SCRIPT_NUMBER, .number = written++};
            ok = js_write_computed(p, offset, roots[0], key, roots[1]);
        }
        js_release(p, roots[1]);
        roots[1] = (js_value){0};
        if (!ok) break;
    }
    p->live_bytes -= capacity * sizeof(*stack);
    free(stack);
    p->active = root.caller;
    if (ok) *out = roots[0];
    return ok;
}

bool js_array_method(program *p, js_value callee, const js_value *args, size_t argc,
                     size_t offset, js_value *out) {
    js_value array = {.kind = SB_SCRIPT_OBJECT, .object = callee.object};
    if (!callee.object_receiver || !js_is_array(array))
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid array receiver");
    js_object *object = array.object;
    if (callee.method == JS_INTRINSIC_ARRAY_TO_SORTED || callee.method == JS_INTRINSIC_ARRAY_SORT)
        return array_sort(p, array, callee.method == JS_INTRINSIC_ARRAY_TO_SORTED, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_FLAT)
        return array_flat(p, array, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_SPLICE)
        return array_splice(p, array, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_TO_SPLICED)
        return array_to_spliced(p, array, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_UNSHIFT)
        return array_unshift(p, array, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_SHIFT)
        return array_shift(p, array, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_COPY_WITHIN)
        return array_copy_within(p, array, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_TO_REVERSED || callee.method == JS_INTRINSIC_ARRAY_WITH)
        return array_copy_change(p, array, callee.method, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_LAST_INDEX_OF)
        return array_last_index(p, object, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_FILL)
        return array_fill(p, array, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_CONCAT)
        return array_concat(p, array, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_REVERSE)
        return array_reverse(p, array, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_AT)
        return array_at(p, object, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_JOIN)
        return array_join(p, object, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_SLICE)
        return array_slice(p, object, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_INCLUDES || callee.method == JS_INTRINSIC_ARRAY_INDEX_OF)
        return array_search(p, object, callee.method, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_ARRAY_PUSH) {
        if (argc > (size_t)UINT32_MAX - object->array_length)
            return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "array length exceeded");
        for (size_t i = 0; i < argc; ++i) {
            if (!js_step(&p->s, offset)) return false;
            js_value key = {.kind = SB_SCRIPT_NUMBER, .number = object->array_length};
            if (!js_write_computed(p, offset, array, key, args[i])) return false;
        }
        *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = object->array_length};
        return true;
    }
    if (callee.method != JS_INTRINSIC_ARRAY_POP)
        return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid array method");
    *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
    if (!object->array_length) return true;
    uint32_t last = object->array_length - 1;
    property **link = &object->fields;
    while (*link) {
        if (!js_step(&p->s, offset)) return false;
        property *field = *link; uint32_t index;
        if (stored_array_index(p, field, &index) && index == last) {
            *out = js_retain(field->value);
            *link = field->next; release_field(p, field); break;
        }
        link = &field->next;
    }
    object->array_length = last;
    return true;
}

bool js_read_property(program *p, const instruction *key, js_value base, js_value *out) {
    if (base.kind == SB_SCRIPT_NULL || base.kind == SB_SCRIPT_UNDEFINED)
        return js_raise(&p->s, SB_SCRIPT_TYPE, key->offset, "expected plain object");
    if (base.kind != SB_SCRIPT_OBJECT) {
        /* Own named fields only. Primitive reads need no wrapper allocation.
         * Leave unimplemented function metadata explicit. */
        size_t at = key->offset, length = key->name.length;
        bool is_length = js_matches(p, at, length, "length");
        if (base.kind == SB_SCRIPT_FUNCTION) {
            if (base.function == JS_INTRINSIC_FUNCTION && base.method == JS_INTRINSIC_ARRAY &&
                (js_matches(p, at, length, "isArray") || js_matches(p, at, length, "from"))) {
                unsigned method = js_matches(p, at, length, "isArray") ? JS_INTRINSIC_IS_ARRAY : JS_INTRINSIC_ARRAY_FROM;
                *out = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = JS_INTRINSIC_FUNCTION,
                                  .method = method, .instance = method};
                return true;
            }
            if (base.function == JS_INTRINSIC_FUNCTION)
                return js_fail(&p->s, SB_SCRIPT_TYPE, at, "unsupported intrinsic property");
            if (base.function == SIZE_MAX || js_matches(p, at, length, "name") ||
                js_matches(p, at, length, "prototype") || js_matches(p, at, length, "caller") ||
                js_matches(p, at, length, "arguments"))
                return js_fail(&p->s, SB_SCRIPT_TYPE, at, "unsupported function property");
            if (is_length) {
                *out = (js_value){.kind = SB_SCRIPT_NUMBER,
                                  .number = (double)p->functions[base.function].parameters};
                return true;
            }
        } else if (base.kind == SB_SCRIPT_STRING) {
            if (is_length) {
                *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = (double)base.string->length};
                return true;
            }
            unsigned method = string_method_key(p, at, length, NULL);
            if (method) {
                *out = string_method_value(method, base, key->token == JS_LPAREN);
                return true;
            }
        }
        *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
        return true;
    }
    if (base.object->host_id) {
        if (!p->host.read)
            return js_fail(&p->s, SB_SCRIPT_TYPE, key->offset, "unsupported host property");
        return p->host.read(p, key, base.object->host_id, base,
                            js_host_payload(base), out);
    }
    if (base.object->array && js_matches(p, key->offset, key->name.length, "length")) {
        *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = base.object->array_length};
        return true;
    }
    property *field;
    if (!lookup(p, p->s.source + key->offset, key->name.length, key->offset, base, &field)) return false;
    unsigned method = 0;
    if (!field && base.object->array) {
        if (js_matches(p, key->offset, key->name.length, "push")) method = JS_INTRINSIC_ARRAY_PUSH;
        else if (js_matches(p, key->offset, key->name.length, "pop")) method = JS_INTRINSIC_ARRAY_POP;
        else if (js_matches(p, key->offset, key->name.length, "includes")) method = JS_INTRINSIC_ARRAY_INCLUDES;
        else if (js_matches(p, key->offset, key->name.length, "indexOf")) method = JS_INTRINSIC_ARRAY_INDEX_OF;
        else if (js_matches(p, key->offset, key->name.length, "slice")) method = JS_INTRINSIC_ARRAY_SLICE;
        else if (js_matches(p, key->offset, key->name.length, "join")) method = JS_INTRINSIC_ARRAY_JOIN;
        else if (js_matches(p, key->offset, key->name.length, "at")) method = JS_INTRINSIC_ARRAY_AT;
        else if (js_matches(p, key->offset, key->name.length, "reverse")) method = JS_INTRINSIC_ARRAY_REVERSE;
        else if (js_matches(p, key->offset, key->name.length, "concat")) method = JS_INTRINSIC_ARRAY_CONCAT;
        else if (js_matches(p, key->offset, key->name.length, "fill")) method = JS_INTRINSIC_ARRAY_FILL;
        else if (js_matches(p, key->offset, key->name.length, "lastIndexOf")) method = JS_INTRINSIC_ARRAY_LAST_INDEX_OF;
        else if (js_matches(p, key->offset, key->name.length, "toReversed")) method = JS_INTRINSIC_ARRAY_TO_REVERSED;
        else if (js_matches(p, key->offset, key->name.length, "with")) method = JS_INTRINSIC_ARRAY_WITH;
        else if (js_matches(p, key->offset, key->name.length, "copyWithin")) method = JS_INTRINSIC_ARRAY_COPY_WITHIN;
        else if (js_matches(p, key->offset, key->name.length, "shift")) method = JS_INTRINSIC_ARRAY_SHIFT;
        else if (js_matches(p, key->offset, key->name.length, "unshift")) method = JS_INTRINSIC_ARRAY_UNSHIFT;
        else if (js_matches(p, key->offset, key->name.length, "toSpliced")) method = JS_INTRINSIC_ARRAY_TO_SPLICED;
        else if (js_matches(p, key->offset, key->name.length, "splice")) method = JS_INTRINSIC_ARRAY_SPLICE;
        else if (js_matches(p, key->offset, key->name.length, "flat")) method = JS_INTRINSIC_ARRAY_FLAT;
        else if (js_matches(p, key->offset, key->name.length, "toSorted")) method = JS_INTRINSIC_ARRAY_TO_SORTED;
        else if (js_matches(p, key->offset, key->name.length, "sort")) method = JS_INTRINSIC_ARRAY_SORT;
        else if (js_matches(p, key->offset, key->name.length, "forEach")) method = JS_INTRINSIC_ARRAY_FOR_EACH;
        else if (js_matches(p, key->offset, key->name.length, "map")) method = JS_INTRINSIC_ARRAY_MAP;
        else if (js_matches(p, key->offset, key->name.length, "filter")) method = JS_INTRINSIC_ARRAY_FILTER;
        else if (js_matches(p, key->offset, key->name.length, "some")) method = JS_INTRINSIC_ARRAY_SOME;
        else if (js_matches(p, key->offset, key->name.length, "every")) method = JS_INTRINSIC_ARRAY_EVERY;
        else if (js_matches(p, key->offset, key->name.length, "find")) method = JS_INTRINSIC_ARRAY_FIND;
        else if (js_matches(p, key->offset, key->name.length, "findIndex")) method = JS_INTRINSIC_ARRAY_FIND_INDEX;
        else if (js_matches(p, key->offset, key->name.length, "findLast")) method = JS_INTRINSIC_ARRAY_FIND_LAST;
        else if (js_matches(p, key->offset, key->name.length, "findLastIndex")) method = JS_INTRINSIC_ARRAY_FIND_LAST_INDEX;
        else if (js_matches(p, key->offset, key->name.length, "reduce")) method = JS_INTRINSIC_ARRAY_REDUCE;
        else if (js_matches(p, key->offset, key->name.length, "reduceRight")) method = JS_INTRINSIC_ARRAY_REDUCE_RIGHT;
        else if (js_matches(p, key->offset, key->name.length, "flatMap")) method = JS_INTRINSIC_ARRAY_FLAT_MAP;
    }
    *out = field ? js_retain(field->value) : method ? array_method_value(method, base, key->token == JS_LPAREN) :
           (js_value){.kind = SB_SCRIPT_UNDEFINED};
    return true;
}

static bool write_property(program *p, const char *static_key, size_t length, size_t offset,
                           js_value base, js_value value) {
    property *field;
    const char *key = static_key ? static_key : p->s.source + offset;
    if (!lookup(p, key, length, offset, base, &field)) return false;
    if (!field) {
        /* The caller keeps both operands rooted until the write completes. */
        field = js_reserve(p, 1, sizeof(*field), offset);
        if (!field) return false;
        field->static_key = static_key;
        field->offset = offset;
        field->length = length;
        field->next = base.object->fields;
        base.object->fields = field;
    } else js_release(p, field->value);
    field->value = js_retain(value);
    return true;
}

bool js_write_property(program *p, const instruction *key, js_value base, js_value value) {
    if (base.kind == SB_SCRIPT_FUNCTION)
        return js_fail(&p->s, SB_SCRIPT_TYPE, key->offset, "expected plain object");
    if (base.kind != SB_SCRIPT_OBJECT)
        return js_raise(&p->s, SB_SCRIPT_TYPE, key->offset, "expected plain object");
    if (base.object->host_id) {
        if (!p->host.write)
            return js_fail(&p->s, SB_SCRIPT_TYPE, key->offset, "read-only host property");
        return p->host.write(p, key, base.object->host_id, value);
    }
    if (base.object->array && js_matches(p, key->offset, key->name.length, "length"))
        return set_array_length(p, base.object, value, key->offset);
    return write_property(p, NULL, key->name.length, key->offset, base, value);
}

bool js_error_object(program *p, sb_script_status status, const char *message,
                     size_t offset, js_value *out) {
    if (!js_new_object(p, offset, out)) return false;
    const char *names[] = {"name", "message"};
    const char *values[] = {sb_script_status_name(status), message};
    for (size_t i = 0; i < 2; ++i) {
        js_value value;
        if (!js_ascii_string(p, values[i], offset, &value)) return false;
        bool ok = write_property(p, names[i], strlen(names[i]), offset, *out, value);
        js_release(p, value);
        if (!ok) return false;
    }
    return true;
}

/* Use the objects themselves as the worklist. No allocation or recursion
 * is needed when memory is already tight, even for deeply cyclic graphs. */
static void mark(js_object **pending, js_value value) {
    if (value.kind != SB_SCRIPT_OBJECT &&
        !(value.kind == SB_SCRIPT_FUNCTION && value.object_receiver)) return;
    if (!value.object || value.object->marked) return;
    js_object *obj = value.object;
    obj->marked = true;
    obj->pending = *pending;
    *pending = obj;
}

static void drop_field(program *p, js_object *obj) {
    property *field = obj->fields;
    obj->fields = field->next;
    release_field(p, field);
}

static void unlink_object(program *p, js_object **link) {
    js_object *obj = *link;
    *link = obj->next;
    if (obj->host_id == SIZE_MAX) {
        host_payload *payload = (host_payload *)obj;
        p->live_bytes -= sizeof(*payload) + payload->bytes;
    } else p->live_bytes -= sizeof(*obj);
    free(obj);
}

bool js_collect(program *p, size_t offset) {
    js_object *pending = NULL;
    mark(&pending, p->host_root);
    for (size_t i = 0; i < p->used; ++i) {
        if (!js_step(&p->s, offset)) goto aborted;
        cell *c = &p->bindings[i].global;
        if (c->initialized) mark(&pending, c->value);
    }
    for (frame *f = p->active; f; f = f->caller) {
        if (!js_step(&p->s, offset)) goto aborted;
        mark(&pending, f->completion);
        for (size_t i = 0; i < f->top; ++i) {
            if (!js_step(&p->s, offset)) goto aborted;
            mark(&pending, f->stack[i]);
        }
        for (size_t i = 0; i < f->local_count; ++i) {
            if (!js_step(&p->s, offset)) goto aborted;
            if (f->locals[i].initialized) mark(&pending, f->locals[i].value);
        }
    }
    while (pending) {
        js_object *obj = pending;
        pending = obj->pending;
        obj->pending = NULL;
        for (property *field = obj->fields; field; field = field->next) {
            if (!js_step(&p->s, offset)) goto aborted;
            mark(&pending, field->value);
        }
    }

    /* Keep the list valid after every removal, including a partial sweep. */
    js_object **link = &p->objects;
    while (*link) {
        if (!js_step(&p->s, offset)) goto aborted;
        js_object *obj = *link;
        if (obj->marked) {
            obj->marked = false;
            link = &obj->next;
        } else {
            while (obj->fields) {
                if (!js_step(&p->s, offset)) goto aborted;
                drop_field(p, obj);
            }
            unlink_object(p, link);
        }
    }
    p->payloads_since_gc = 0;
    return true;

aborted:
    /* A later call can reuse the realm. Reset every surviving object even
     * when work or cancellation budgets have already been exhausted. */
    for (js_object *obj = p->objects; obj; obj = obj->next) {
        obj->marked = false;
        obj->pending = NULL;
    }
    return false;
}

void js_free_objects(program *p) {
    while (p->objects) {
        while (p->objects->fields) drop_field(p, p->objects);
        unlink_object(p, &p->objects);
    }
}
