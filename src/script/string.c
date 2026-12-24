#include "program.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Charge one step per block of text read or copied, in addition to the
 * instruction itself. Long comparisons and copies remain interruptible. */
enum { TEXT_BLOCK = 64 };

js_value js_retain(js_value value) {
    if (value.kind == SB_SCRIPT_STRING || (value.kind == SB_SCRIPT_FUNCTION && value.string_receiver))
        ++value.string->refs;
    return value;
}

void js_release(program *p, js_value value) {
    if (value.kind != SB_SCRIPT_STRING && !(value.kind == SB_SCRIPT_FUNCTION && value.string_receiver)) return;
    if (--value.string->refs) return;
    p->live_bytes -= sizeof(js_string) + value.string->length * sizeof(uint16_t);
    free(value.string);
}

js_string *js_create_string(program *p, size_t length, size_t offset) {
    if (length > (SIZE_MAX - sizeof(js_string)) / sizeof(uint16_t)) {
        js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "string too long");
        return NULL;
    }
    size_t bytes = sizeof(js_string) + length * sizeof(uint16_t);
    js_string *s = js_reserve(p, 1, bytes, offset);
    if (s) {
        s->refs = 1;
        s->length = length;
    }
    return s;
}

/* Search positions and comparisons are in UTF-16 code units. */
static bool string_search(program *p, js_value callee, const js_value *args, size_t argc,
                          size_t offset, js_value *out) {
    const js_string *text = callee.string;
    js_value needle = {0};
    js_value value = argc ? args[0] : (js_value){.kind = SB_SCRIPT_UNDEFINED};
    if (!js_property_key(p, value, offset, &needle)) return false;
    bool reverse = callee.method == JS_INTRINSIC_STRING_LAST_INDEX_OF;
    bool index_result = reverse || callee.method == JS_INTRINSIC_STRING_INDEX_OF;
    double position = (callee.method == JS_INTRINSIC_STRING_ENDS_WITH || reverse) ? (double)text->length : 0;
    bool ok = true, match = false;
    size_t found = 0;
    if (argc > 1 && args[1].kind != SB_SCRIPT_UNDEFINED) {
        switch (args[1].kind) {
            case SB_SCRIPT_NUMBER: position = args[1].number; break;
            case SB_SCRIPT_BOOLEAN: position = args[1].number != 0; break;
            case SB_SCRIPT_NULL: position = 0; break;
            case SB_SCRIPT_STRING:
                ok = js_string_number(p, args[1].string, offset, &position);
                break;
            default:
                ok = js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported position conversion");
        }
    }
    if (!ok) goto done;
    if (isnan(position)) position = reverse ? (double)text->length : 0;
    if (position < 0) position = 0;
    else if (position > (double)text->length) position = (double)text->length;
    else position = trunc(position);
    size_t at = (size_t)position;
    size_t n = needle.string->length;
    size_t last;
    if (reverse) {
        if (n > text->length) goto done;
        if (at > text->length - n) at = text->length - n;
        last = 0;
    } else if (callee.method == JS_INTRINSIC_STRING_ENDS_WITH) {
        if (n > at) goto done;
        at -= n;
        last = at;
    } else {
        if (n > text->length - at) goto done;
        last = callee.method == JS_INTRINSIC_STRING_STARTS_WITH ? at : text->length - n;
    }
    for (;;) {
        if (!js_step(&p->s, offset)) { ok = false; goto done; }
        size_t i = 0;
        while (i < n) {
            if (!(i % TEXT_BLOCK) && !js_step(&p->s, offset)) { ok = false; goto done; }
            if (text->units[at + i] != needle.string->units[i]) break;
            ++i;
        }
        if (i == n) { match = true; found = at; break; }
        if (at == last) break;
        if (reverse) --at;
        else ++at;
    }
done:
    js_release(p, needle);
    if (ok) {
        if (index_result) *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = match ? (double)found : -1};
        else *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = match};
    }
    return ok;
}

static bool string_extract_index(program *p, js_value value, size_t offset, double *index) {
    switch (value.kind) {
        case SB_SCRIPT_NUMBER: *index = value.number; break;
        case SB_SCRIPT_BOOLEAN: *index = value.number != 0; break;
        case SB_SCRIPT_NULL: case SB_SCRIPT_UNDEFINED: *index = 0; break;
        case SB_SCRIPT_STRING:
            if (!js_string_number(p, value.string, offset, index)) return false;
            break;
        default: return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported index conversion");
    }
    if (isnan(*index)) *index = 0;
    else if (isfinite(*index)) *index = trunc(*index);
    return true;
}

/* Extract by UTF-16 code unit, charging copying in blocks and freeing partial results on failure. */
static bool string_extract(program *p, js_value callee, const js_value *args, size_t argc,
                           size_t offset, js_value *out) {
    const js_string *text = callee.string;
    bool slice = callee.method == JS_INTRINSIC_STRING_SLICE;
    bool substr = callee.method == JS_INTRINSIC_STRING_SUBSTR;
    bool range = slice || substr || callee.method == JS_INTRINSIC_STRING_SUBSTRING;
    double first = 0, last = (double)text->length;
    if (argc && !string_extract_index(p, args[0], offset, &first)) return false;
    if (range && argc > 1 && args[1].kind != SB_SCRIPT_UNDEFINED &&
        !string_extract_index(p, args[1], offset, &last)) return false;
    if (!range) {
        bool valid = first >= 0 && first < (double)text->length;
        if (callee.method == JS_INTRINSIC_STRING_CHAR_CODE_AT) {
            *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = valid ? text->units[(size_t)first] : NAN};
            return true;
        }
        size_t count = valid ? 1 : 0;
        js_string *result = js_create_string(p, count, offset);
        if (!result) return false;
        if (valid) result->units[0] = text->units[(size_t)first];
        *out = (js_value){.kind = SB_SCRIPT_STRING, .string = result};
        return true;
    }
    if ((slice || substr) && first < 0) first += (double)text->length;
    if (slice && last < 0) last += (double)text->length;
    if (first < 0) first = 0;
    else if (first > (double)text->length) first = (double)text->length;
    if (substr) {
        if (last < 0) last = 0;
        if (last > (double)text->length - first) last = (double)text->length - first;
        last += first;
    }
    if (last < 0) last = 0;
    else if (last > (double)text->length) last = (double)text->length;
    if (!slice && !substr && first > last) { double temp = first; first = last; last = temp; }
    size_t start = (size_t)first, end = (size_t)last;
    size_t length = end > start ? end - start : 0;
    js_string *result = js_create_string(p, length, offset);
    if (!result) return false;
    js_value value = {.kind = SB_SCRIPT_STRING, .string = result};
    for (size_t i = 0; i < length; ++i) {
        if (!(i % TEXT_BLOCK) && !js_step(&p->s, offset)) { js_release(p, value); return false; }
        result->units[i] = text->units[start + i];
    }
    *out = value;
    return true;
}

/* Append a copied range while the array remains rooted in the caller's temporary frame. */
static bool split_append(program *p, js_value array, const js_string *text, size_t start, size_t end,
                         uint32_t index, size_t offset) {
    js_string *part = js_create_string(p, end - start, offset);
    if (!part) return false;
    js_value value = {.kind = SB_SCRIPT_STRING, .string = part};
    bool ok = true;
    for (size_t i = 0; i < end - start; ++i) {
        if (!(i % TEXT_BLOCK) && !js_step(&p->s, offset)) { ok = false; break; }
        part->units[i] = text->units[start + i];
    }
    if (ok) {
        js_value key = {.kind = SB_SCRIPT_NUMBER, .number = index};
        ok = js_write_computed(p, offset, array, key, value);
    }
    js_release(p, value);
    return ok;
}

static bool string_split(program *p, js_value callee, const js_value *args, size_t argc,
                         size_t offset, js_value *out) {
    const js_string *text = callee.string;
    uint32_t limit = UINT32_MAX;
    if (argc > 1 && args[1].kind != SB_SCRIPT_UNDEFINED) {
        double number;
        if (!string_extract_index(p, args[1], offset, &number)) return false;
        if (!isfinite(number) || number == 0) limit = 0;
        else {
            number = fmod(number, 4294967296.0);
            if (number < 0) number += 4294967296.0;
            limit = (uint32_t)number;
        }
    }
    js_value separator = {.kind = SB_SCRIPT_UNDEFINED};
    bool defined = argc && args[0].kind != SB_SCRIPT_UNDEFINED;
    if (defined && !js_property_key(p, args[0], offset, &separator)) return false;
    js_value array = {0};
    if (!js_new_array(p, offset, &array)) { js_release(p, separator); return false; }
    frame root = {.caller = p->active, .stack = &array, .top = 1};
    p->active = &root;
    bool ok = true;
    uint32_t count = 0;
    if (!limit) goto done;
    if (!defined) {
        ok = split_append(p, array, text, 0, text->length, count, offset);
        goto done;
    }
    size_t n = separator.string->length;
    if (!n) {
        for (size_t i = 0; i < text->length && count < limit; ++i) {
            if (!js_step(&p->s, offset) || !split_append(p, array, text, i, i + 1, count, offset)) {
                ok = false;
                goto done;
            }
            ++count;
        }
        goto done;
    }
    size_t start = 0, pos = 0;
    while (pos <= text->length && n <= text->length - pos) {
        if (!js_step(&p->s, offset)) { ok = false; goto done; }
        size_t i = 0;
        while (i < n) {
            if (!(i % TEXT_BLOCK) && !js_step(&p->s, offset)) { ok = false; goto done; }
            if (text->units[pos + i] != separator.string->units[i]) break;
            ++i;
        }
        if (i != n) { ++pos; continue; }
        if (!split_append(p, array, text, start, pos, count, offset)) { ok = false; goto done; }
        if (++count == limit) goto done;
        pos += n;
        start = pos;
    }
    ok = split_append(p, array, text, start, text->length, count, offset);
done:
    p->active = root.caller;
    js_release(p, separator);
    if (ok) *out = array;
    return ok;
}

/* ECMAScript whitespace is defined over UTF-16 units, not locale whitespace. */
static bool string_trim(program *p, js_value callee, size_t offset, js_value *out) {
    const js_string *text = callee.string;
    size_t start = 0, end = text->length, scanned = 0;
    if (callee.method != JS_INTRINSIC_STRING_TRIM_END) {
        while (start < end) {
            if (!(scanned++ % TEXT_BLOCK) && !js_step(&p->s, offset)) return false;
            if (!js_ecma_whitespace(text->units[start])) break;
            ++start;
        }
    }
    if (callee.method != JS_INTRINSIC_STRING_TRIM_START) {
        while (end > start) {
            if (!(scanned++ % TEXT_BLOCK) && !js_step(&p->s, offset)) return false;
            if (!js_ecma_whitespace(text->units[end - 1])) break;
            --end;
        }
    }
    if (!start && end == text->length) {
        *out = js_retain((js_value){.kind = SB_SCRIPT_STRING, .string = callee.string});
        return true;
    }
    js_string *trimmed = js_create_string(p, end - start, offset);
    if (!trimmed) return false;
    js_value value = {.kind = SB_SCRIPT_STRING, .string = trimmed};
    for (size_t i = 0; i < end - start; ++i) {
        if (!(i % TEXT_BLOCK) && !js_step(&p->s, offset)) { js_release(p, value); return false; }
        trimmed->units[i] = text->units[start + i];
    }
    *out = value;
    return true;
}

typedef struct {
    program *p;
    size_t offset, length;
    uint16_t *output; /* Null during the measuring pass. */
} replace_writer;

static bool replace_emit(replace_writer *writer, const uint16_t *units, size_t length) {
    size_t max_units = (SIZE_MAX - sizeof(js_string)) / sizeof(uint16_t);
    if (length > max_units - writer->length)
        return js_fail(&writer->p->s, SB_SCRIPT_LIMIT, writer->offset, "string too long");
    for (size_t i = 0; i < length; i += TEXT_BLOCK) {
        if (!js_step(&writer->p->s, writer->offset)) return false;
        size_t block = length - i < TEXT_BLOCK ? length - i : TEXT_BLOCK;
        if (writer->output) memcpy(writer->output + writer->length + i, units + i, block * sizeof(uint16_t));
    }
    writer->length += length;
    return true;
}

static bool replace_substitution(replace_writer *writer, const js_string *text,
                                 const js_string *replacement, size_t at, size_t match_length) {
    size_t start = 0, i = 0, next_step = 0;
    while (i < replacement->length) {
        /* A substitution consumes two units, so exact block boundaries can
         * be skipped. Charge based on progress instead of i modulo 64. */
        if (i >= next_step) {
            if (!js_step(&writer->p->s, writer->offset)) return false;
            next_step = i + TEXT_BLOCK;
        }
        if (replacement->units[i] != '$' || i + 1 == replacement->length) { ++i; continue; }
        uint16_t next = replacement->units[i + 1];
        if (next != '$' && next != '&' && next != '`' && next != '\'') { ++i; continue; }
        if (!replace_emit(writer, replacement->units + start, i - start)) return false;
        if (next == '$') {
            if (!replace_emit(writer, replacement->units + i, 1)) return false;
        } else if (next == '&') {
            if (!replace_emit(writer, text->units + at, match_length)) return false;
        } else if (next == '`') {
            if (!replace_emit(writer, text->units, at)) return false;
        } else {
            size_t suffix = at + match_length;
            if (!replace_emit(writer, text->units + suffix, text->length - suffix)) return false;
        }
        i += 2;
        start = i;
    }
    return replace_emit(writer, replacement->units + start, replacement->length - start);
}

/* The measuring and copying passes use the same bounded UTF-16 scan. */
static bool replace_pass(replace_writer *writer, const js_string *text, const js_string *search,
                         const js_string *replacement, bool all, bool *found) {
    size_t at = 0, copied = 0, n = search->length;
    *found = false;
    while (at <= text->length && n <= text->length - at) {
        if (!js_step(&writer->p->s, writer->offset)) return false;
        size_t i = 0;
        while (i < n) {
            if (!(i % TEXT_BLOCK) && !js_step(&writer->p->s, writer->offset)) return false;
            if (text->units[at + i] != search->units[i]) break;
            ++i;
        }
        if (i != n) { ++at; continue; }
        *found = true;
        if (!replace_emit(writer, text->units + copied, at - copied) ||
            !replace_substitution(writer, text, replacement, at, n)) return false;
        copied = at + n;
        if (!all) break;
        if (n) at = copied;
        else if (at < text->length) ++at;
        else break;
    }
    return replace_emit(writer, text->units + copied, text->length - copied);
}

static bool string_replace(program *p, js_value callee, const js_value *args, size_t argc,
                           size_t offset, js_value *out) {
    js_value search = {.kind = SB_SCRIPT_UNDEFINED}, replacement = {.kind = SB_SCRIPT_UNDEFINED};
    js_value first = argc ? args[0] : (js_value){.kind = SB_SCRIPT_UNDEFINED};
    js_value second = argc > 1 ? args[1] : (js_value){.kind = SB_SCRIPT_UNDEFINED};
    if (!js_property_key(p, first, offset, &search)) return false;
    if (!js_property_key(p, second, offset, &replacement)) { js_release(p, search); return false; }
    bool found = false, ok;
    bool all = callee.method == JS_INTRINSIC_STRING_REPLACE_ALL;
    replace_writer writer = {.p = p, .offset = offset};
    ok = replace_pass(&writer, callee.string, search.string, replacement.string, all, &found);
    if (ok && !found) {
        *out = js_retain((js_value){.kind = SB_SCRIPT_STRING, .string = callee.string});
    } else if (ok) {
        size_t length = writer.length;
        js_string *result = js_create_string(p, length, offset);
        if (!result) ok = false;
        else {
            js_value value = {.kind = SB_SCRIPT_STRING, .string = result};
            writer.output = result->units;
            writer.length = 0;
            ok = replace_pass(&writer, callee.string, search.string, replacement.string, all, &found);
            if (ok) *out = value;
            else js_release(p, value);
        }
    }
    js_release(p, replacement);
    js_release(p, search);
    return ok;
}

/* padStart/padEnd repeat and truncate the filler in UTF-16 units. */
static bool string_pad(program *p, js_value callee, const js_value *args, size_t argc,
                       size_t offset, js_value *out) {
    const js_string *text = callee.string;
    double target = 0;
    if (argc && !string_extract_index(p, args[0], offset, &target)) return false;
    if (target <= (double)text->length) {
        *out = js_retain((js_value){.kind = SB_SCRIPT_STRING, .string = callee.string});
        return true;
    }
    const double max_length = 9007199254740991.0;
    if (target > max_length) target = max_length;
    const uint16_t space = ' ';
    const uint16_t *fill = &space;
    size_t fill_length = 1;
    js_value filler = {.kind = SB_SCRIPT_UNDEFINED};
    if (argc > 1 && args[1].kind != SB_SCRIPT_UNDEFINED) {
        if (!js_property_key(p, args[1], offset, &filler)) return false;
        fill = filler.string->units;
        fill_length = filler.string->length;
    }
    if (!fill_length) {
        js_release(p, filler);
        *out = js_retain((js_value){.kind = SB_SCRIPT_STRING, .string = callee.string});
        return true;
    }
    size_t max_units = (SIZE_MAX - sizeof(js_string)) / sizeof(uint16_t);
    if (target > (double)max_units) {
        js_release(p, filler);
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "string too long");
    }
    size_t length = (size_t)target, padding = length - text->length;
    js_string *result = js_create_string(p, length, offset);
    if (!result) { js_release(p, filler); return false; }
    js_value value = {.kind = SB_SCRIPT_STRING, .string = result};
    bool start = callee.method == JS_INTRINSIC_STRING_PAD_START, ok = true;
    for (size_t i = 0; i < length; ++i) {
        if (!(i % TEXT_BLOCK) && !js_step(&p->s, offset)) { ok = false; break; }
        if (start) result->units[i] = i < padding ? fill[i % fill_length] : text->units[i - padding];
        else result->units[i] = i < text->length ? text->units[i] : fill[(i - text->length) % fill_length];
    }
    js_release(p, filler);
    if (!ok) { js_release(p, value); return false; }
    *out = value;
    return true;
}

/* Convert each argument before allocating the final UTF-16 string. */
static bool string_concat(program *p, js_value callee, const js_value *args, size_t argc,
                          size_t offset, js_value *out) {
    if (argc > SIZE_MAX / sizeof(js_value))
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "too many arguments");
    js_value *parts = argc ? js_reserve(p, argc, sizeof(*parts), offset) : NULL;
    if (argc && !parts) return false;
    size_t used = 0, length = callee.string->length;
    size_t max_units = (SIZE_MAX - sizeof(js_string)) / sizeof(uint16_t);
    bool ok = true;
    for (size_t i = 0; i < argc; ++i) {
        if (!js_step(&p->s, offset) || !js_property_key(p, args[i], offset, &parts[i])) { ok = false; break; }
        ++used;
        if (parts[i].string->length > max_units - length) {
            ok = js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "string too long");
            break;
        }
        length += parts[i].string->length;
    }
    if (ok && length == callee.string->length) {
        *out = js_retain((js_value){.kind = SB_SCRIPT_STRING, .string = callee.string});
    } else if (ok) {
        js_string *result = js_create_string(p, length, offset);
        if (!result) ok = false;
        else {
            js_value value = {.kind = SB_SCRIPT_STRING, .string = result};
            size_t written = 0;
            for (size_t i = 0; ok && i <= argc; ++i) {
                const js_string *part = i ? parts[i - 1].string : callee.string;
                for (size_t j = 0; j < part->length; j += TEXT_BLOCK) {
                    if (!js_step(&p->s, offset)) { ok = false; break; }
                    size_t n = part->length - j < TEXT_BLOCK ? part->length - j : TEXT_BLOCK;
                    memcpy(result->units + written, part->units + j, n * sizeof(uint16_t));
                    written += n;
                }
            }
            if (ok) *out = value;
            else js_release(p, value);
        }
    }
    for (size_t i = 0; i < used; ++i) js_release(p, parts[i]);
    if (parts) { p->live_bytes -= argc * sizeof(*parts); free(parts); }
    return ok;
}

/* Repeat UTF-16 units, accounting for each block and releasing partial output
 * on cancellation or exhaustion. Empty strings need no count-sized work. */
static bool string_repeat(program *p, js_value callee, const js_value *args, size_t argc,
                          size_t offset, js_value *out) {
    const js_string *text = callee.string;
    double count = 0;
    if (argc && !string_extract_index(p, args[0], offset, &count)) return false;
    if (count < 0 || isinf(count))
        return js_raise(&p->s, SB_SCRIPT_RANGE, offset, "invalid repeat count");
    if (!text->length || count == 1) {
        *out = js_retain((js_value){.kind = SB_SCRIPT_STRING, .string = callee.string});
        return true;
    }
    size_t max_units = (SIZE_MAX - sizeof(js_string)) / sizeof(uint16_t);
    if (count > (double)(max_units / text->length))
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "string too long");
    size_t copies = (size_t)count;
    if (copies > max_units / text->length)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "string too long");
    size_t length = copies * text->length;
    js_string *result = js_create_string(p, length, offset);
    if (!result) return false;
    js_value value = {.kind = SB_SCRIPT_STRING, .string = result};
    for (size_t i = 0; i < length; ++i) {
        if (!(i % TEXT_BLOCK) && !js_step(&p->s, offset)) { js_release(p, value); return false; }
        result->units[i] = text->units[i % text->length];
    }
    *out = value;
    return true;
}

/* Inspect each code unit so pairs that cross a work block cannot skip a poll. */
static bool unpaired_surrogate(const js_string *s, size_t i) {
    uint16_t unit = s->units[i];
    if (unit >= 0xd800 && unit <= 0xdbff)
        return i + 1 == s->length || s->units[i+1] < 0xdc00 || s->units[i+1] > 0xdfff;
    if (unit >= 0xdc00 && unit <= 0xdfff)
        return !i || s->units[i-1] < 0xd800 || s->units[i-1] > 0xdbff;
    return false;
}
static bool string_wellformed(program *p, js_value callee, size_t offset, js_value *out) {
    const js_string *text = callee.string;
    bool wellformed = true;
    for (size_t i = 0; i < text->length; ++i) {
        if (!(i % TEXT_BLOCK) && !js_step(&p->s, offset)) return false;
        if (unpaired_surrogate(text, i)) { wellformed = false; break; }
    }
    if (callee.method == JS_INTRINSIC_STRING_IS_WELL_FORMED) {
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = wellformed};
        return true;
    }
    if (wellformed) {
        *out = js_retain((js_value){.kind = SB_SCRIPT_STRING, .string = callee.string});
        return true;
    }
    js_string *result = js_create_string(p, text->length, offset);
    if (!result) return false;
    js_value value = {.kind = SB_SCRIPT_STRING, .string = result};
    for (size_t i = 0; i < text->length; ++i) {
        if (!(i % TEXT_BLOCK) && !js_step(&p->s, offset)) { js_release(p, value); return false; }
        result->units[i] = unpaired_surrogate(text, i) ? 0xfffd : text->units[i];
    }
    *out = value;
    return true;
}

/* at reads one UTF-16 unit; codePointAt combines a leading surrogate pair. */
bool js_string_method(program *p, js_value callee, const js_value *args, size_t argc,
                      size_t offset, js_value *out) {
    if (!callee.string_receiver || !callee.string)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid string receiver");
    const js_string *text = callee.string;
    if (text->length > UINT64_C(9007199254740991))
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "string too long");
    if (callee.method == JS_INTRINSIC_STRING_STARTS_WITH || callee.method == JS_INTRINSIC_STRING_ENDS_WITH ||
        callee.method == JS_INTRINSIC_STRING_INCLUDES || callee.method == JS_INTRINSIC_STRING_INDEX_OF ||
        callee.method == JS_INTRINSIC_STRING_LAST_INDEX_OF)
        return string_search(p, callee, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_STRING_CONCAT)
        return string_concat(p, callee, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_STRING_REPEAT)
        return string_repeat(p, callee, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_STRING_IS_WELL_FORMED || callee.method == JS_INTRINSIC_STRING_TO_WELL_FORMED)
        return string_wellformed(p, callee, offset, out);
    if (callee.method == JS_INTRINSIC_STRING_PAD_START || callee.method == JS_INTRINSIC_STRING_PAD_END)
        return string_pad(p, callee, args, argc, offset, out);
    if (callee.method == JS_INTRINSIC_STRING_REPLACE || callee.method == JS_INTRINSIC_STRING_REPLACE_ALL)
        return string_replace(p, callee, args, argc, offset, out);
    if (callee.method >= JS_INTRINSIC_STRING_TRIM && callee.method <= JS_INTRINSIC_STRING_TRIM_END)
        return string_trim(p, callee, offset, out);
    if (callee.method == JS_INTRINSIC_STRING_SPLIT)
        return string_split(p, callee, args, argc, offset, out);
    if ((callee.method >= JS_INTRINSIC_STRING_SLICE && callee.method <= JS_INTRINSIC_STRING_CHAR_CODE_AT) ||
        callee.method == JS_INTRINSIC_STRING_SUBSTR)
        return string_extract(p, callee, args, argc, offset, out);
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
    if (callee.method == JS_INTRINSIC_STRING_AT && index < 0) index += (double)text->length;
    if (index < 0 || index >= (double)text->length) return true;
    size_t position = (size_t)index;
    uint16_t first = text->units[position];
    if (callee.method == JS_INTRINSIC_STRING_AT) {
        js_string *result = js_create_string(p, 1, offset);
        if (!result) return false;
        result->units[0] = first;
        *out = (js_value){.kind = SB_SCRIPT_STRING, .string = result};
        return true;
    }
    if (callee.method != JS_INTRINSIC_STRING_CODE_POINT_AT)
        return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid string method");
    uint32_t codepoint = first;
    if (first >= 0xd800 && first <= 0xdbff && position + 1 < text->length) {
        uint16_t second = text->units[position + 1];
        if (second >= 0xdc00 && second <= 0xdfff)
            codepoint = UINT32_C(0x10000) + ((uint32_t)(first - 0xd800) << 10) + (second - 0xdc00);
    }
    *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = codepoint};
    return true;
}

bool js_ascii_string(program *p, const char *text, size_t offset, js_value *out) {
    size_t length = 0;
    while (text[length]) {
        if (!(length % TEXT_BLOCK) && !js_step(&p->s, offset)) return false;
        if ((unsigned char)text[length] >= 128)
            return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid diagnostic text");
        ++length;
    }
    js_string *s = js_create_string(p, length, offset);
    if (!s) return false;
    js_value value = {.kind = SB_SCRIPT_STRING, .string = s};
    for (size_t i = 0; i < length; ++i) {
        if (!(i % TEXT_BLOCK) && !js_step(&p->s, offset)) {
            js_release(p, value);
            return false;
        }
        s->units[i] = (unsigned char)text[i];
    }
    *out = value;
    return true;
}

bool js_string_literal(program *p, js_token token, js_value *out) {
    for (size_t i = 0; i < token.units; i += TEXT_BLOCK)
        if (!js_step(&p->s, token.offset)) return false;
    js_string *s = js_create_string(p, token.units, token.offset);
    if (!s) return false;
    js_value literal = {.kind = SB_SCRIPT_STRING, .string = s};
    if (!js_decode_string(&p->s, token, s->units)) {
        js_release(p, literal);
        return false;
    }
    *out = literal;
    return true;
}

/* A primitive's textual form fits in this scratch space for the supported
 * safe integers and named constants. Avoid locale-dependent formatting. */
typedef struct {
    const uint16_t *units;
    size_t length;
    uint16_t scratch[24];
} text;

static bool as_text(program *p, js_value value, text *out, size_t offset) {
    const char *ascii = NULL;
    switch (value.kind) {
        case SB_SCRIPT_STRING:
            out->units = value.string->units;
            out->length = value.string->length;
            return true;
        case SB_SCRIPT_BOOLEAN: ascii = value.number ? "true" : "false"; break;
        case SB_SCRIPT_UNDEFINED: ascii = "undefined"; break;
        case SB_SCRIPT_NULL: ascii = "null"; break;
        case SB_SCRIPT_NUMBER: {
            double n = value.number;
            if (isnan(n)) ascii = "NaN";
            else if (isinf(n)) ascii = n < 0 ? "-Infinity" : "Infinity";
            else {
                if (fabs(n) > 9007199254740991.0 || trunc(n) != n)
                    return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported number formatting");
                uint64_t digits = (uint64_t)fabs(n);
                size_t end = sizeof(out->scratch) / sizeof(*out->scratch);
                size_t at = end;
                do {
                    out->scratch[--at] = (uint16_t)('0' + digits % 10);
                    digits /= 10;
                } while (digits);
                if (n < 0) out->scratch[--at] = '-';
                out->units = out->scratch + at;
                out->length = end - at;
                return true;
            }
            break;
        }
        case SB_SCRIPT_OBJECT: case SB_SCRIPT_FUNCTION:
            return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported object conversion");
    }
    out->units = out->scratch;
    out->length = strlen(ascii);
    for (size_t i = 0; i < out->length; ++i) out->scratch[i] = (uint16_t)ascii[i];
    return true;
}

static bool copy_units(program *p, uint16_t *dest, const uint16_t *src, size_t length, size_t at) {
    while (length) {
        if (!js_step(&p->s, at)) return false;
        size_t n = length < TEXT_BLOCK ? length : TEXT_BLOCK;
        memcpy(dest, src, n * sizeof(uint16_t));
        dest += n;
        src += n;
        length -= n;
    }
    return true;
}

bool js_property_key(program *p, js_value value, size_t offset, js_value *out) {
    if (value.kind == SB_SCRIPT_STRING) { *out = js_retain(value); return true; }
    text converted;
    if (!as_text(p, value, &converted, offset)) return false;
    js_string *s = js_create_string(p, converted.length, offset);
    if (!s) return false;
    js_value result = {.kind = SB_SCRIPT_STRING, .string = s};
    if (!copy_units(p, s->units, converted.units, converted.length, offset)) {
        js_release(p, result);
        return false;
    }
    *out = result;
    return true;
}

static bool concatenate(program *p, js_value a, js_value b, size_t offset, js_value *out) {
    text left, right;
    if (!as_text(p, a, &left, offset) || !as_text(p, b, &right, offset)) return false;
    if (left.length > SIZE_MAX - right.length)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "string too long");
    js_string *s = js_create_string(p, left.length + right.length, offset);
    if (!s) return false;
    js_value result = {.kind = SB_SCRIPT_STRING, .string = s};
    if (!copy_units(p, s->units, left.units, left.length, offset) ||
        !copy_units(p, s->units + left.length, right.units, right.length, offset)) {
        js_release(p, result);
        return false;
    }
    *out = result;
    return true;
}

bool js_string_binary(program *p, js_token_kind op, js_value a, js_value b,
                      size_t offset, js_value *out) {
    if (op == JS_PLUS) return concatenate(p, a, b, offset, out);
    if (a.kind != b.kind && (op == JS_EQ || op == JS_NE)) {
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = op == JS_NE};
        return true;
    }
    /* Two strings compare lexicographically. Other relational comparisons
     * and the remaining arithmetic operators use numeric conversion. The
     * caller still owns both operands while these temporary values change. */
    if (a.kind != b.kind || op == JS_MINUS || op == JS_STAR || op == JS_SLASH || op == JS_PERCENT || op == JS_POWER ||
        op == JS_BIT_AND || op == JS_BIT_OR || op == JS_BIT_XOR ||
        op == JS_LSHIFT || op == JS_RSHIFT || op == JS_URSHIFT) {
        if (a.kind == SB_SCRIPT_STRING) {
            if (!js_string_number(p, a.string, offset, &a.number)) return false;
            a.kind = SB_SCRIPT_NUMBER;
        }
        if (b.kind == SB_SCRIPT_STRING) {
            if (!js_string_number(p, b.string, offset, &b.number)) return false;
            b.kind = SB_SCRIPT_NUMBER;
        }
        *out = js_binary(op, a, b);
        return true;
    }
    const js_string *x = a.string, *y = b.string;
    int order = (x->length > y->length) - (x->length < y->length);
    if (x != y && (order == 0 || (op != JS_EQ && op != JS_NE))) {
        /* Byte order cannot be used for UTF-16 ordering on little-endian hosts. */
        for (size_t i = 0; i < x->length && i < y->length; ++i) {
            if (!(i % TEXT_BLOCK) && !js_step(&p->s, offset)) return false;
            if (x->units[i] != y->units[i]) {
                order = x->units[i] < y->units[i] ? -1 : 1;
                break;
            }
        }
    }
    bool value;
    switch (op) {
        case JS_EQ: value = order == 0; break;
        case JS_NE: value = order != 0; break;
        case JS_LT: value = order < 0; break;
        case JS_GT: value = order > 0; break;
        case JS_LE: value = order <= 0; break;
        case JS_GE: value = order >= 0; break;
        default: return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported string operation");
    }
    *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = value};
    return true;
}

bool js_publish(program *p, js_value value) {
    sb_script_result *result = p->s.result;
    if (value.kind == SB_SCRIPT_STRING && value.string->length) {
        size_t size = value.string->length;
        uint16_t *units = js_reserve(p, size, sizeof(uint16_t), p->s.length);
        if (!units) return false;
        if (!copy_units(p, units, value.string->units, size, p->s.length)) {
            free(units);
            p->live_bytes -= size * sizeof(uint16_t);
            return false;
        }
        /* The copy belongs to the caller from this point. Count it in the
         * peak for this operation, never as retained realm storage. */
        p->live_bytes -= size * sizeof(uint16_t);
        result->string = units;
        result->string_length = size;
    }
    result->kind = value.kind;
    result->number = value.number;
    return true;
}
