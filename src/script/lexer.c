#include "internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool name_start(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$';
}

static bool digit(unsigned char c) { return c >= '0' && c <= '9'; }
static bool name_part(unsigned char c) { return name_start(c) || digit(c); }
static bool space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

static bool word_is(const char *word, size_t length, const char *expected) {
    return strlen(expected) == length && !memcmp(word, expected, length);
}

static bool reserved(const char *word, size_t length) {
    static const char *const words[] = {
        "await", "case", "class", "debugger", "default",
        "delete", "do", "enum", "export", "extends", "finally", "for",
        "implements", "import", "in", "instanceof", "interface", "new", "package",
        "private", "protected", "public", "static", "super", "switch", "this",
        "var", "with", "yield"
    };
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); ++i)
        if (word_is(word, length, words[i])) return true;
    return false;
}

static int hex(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* On failure position identifies the invalid byte, or the sequence start
 * for a truncated or invalid scalar. NUL remains invalid source text. */
bool js_utf8_next(const char *bytes, size_t limit, size_t *position, uint32_t *value) {
    if (!bytes || !position || !value || *position >= limit) return false;
    size_t at = *position;
    unsigned char first = (unsigned char)bytes[at];
    unsigned count;
    uint32_t n, minimum;
    if (first < 0x80) {
        if (!first) return false;
        *position = at + 1;
        *value = first;
        return true;
    }
    if (first >= 0xc2 && first <= 0xdf) { count = 2; n = first & 0x1f; minimum = 0x80; }
    else if (first >= 0xe0 && first <= 0xef) { count = 3; n = first & 0x0f; minimum = 0x800; }
    else if (first >= 0xf0 && first <= 0xf4) { count = 4; n = first & 7; minimum = 0x10000; }
    else return false;
    if (limit - at < count) return false;
    for (unsigned i = 1; i < count; ++i) {
        unsigned char c = (unsigned char)bytes[at + i];
        if ((c & 0xc0) != 0x80) { *position = at + i; return false; }
        n = (n << 6) | (c & 0x3f);
    }
    if (n < minimum || n > 0x10ffff || (n >= 0xd800 && n <= 0xdfff))
        return false;
    *position = at + count;
    *value = n;
    return true;
}

static bool utf8(js_state *s, size_t *position, size_t limit, uint32_t *value) {
    size_t at = *position, next = at;
    if (!js_utf8_next(s->source, limit, &next, value))
        return js_fail(s, SB_SCRIPT_SYNTAX, next,
                       s->source[at] == '\0' ? "invalid source byte" : "invalid UTF-8");
    *position = next;
    return true;
}

static bool string_literal(js_state *s, size_t start, size_t limit, size_t *end,
                           size_t *units, uint16_t *out, size_t capacity) {
    const char *source = s->source;
    unsigned char quote = (unsigned char)source[start];
    size_t p = start + 1, count = 0;
    while (p < limit) {
        size_t at = p;
        uint32_t cp;
        unsigned char c = (unsigned char)source[p];
        if (c == quote) { *end = p + 1; *units = count; return true; }
        if (c == '\n' || c == '\r')
            return js_fail(s, SB_SCRIPT_SYNTAX, p, "newline in string");
        if (c != '\\') {
            if (!utf8(s, &p, limit, &cp)) return false;
        } else {
            if (++p == limit) return js_fail(s, SB_SCRIPT_SYNTAX, at, "unterminated string");
            c = (unsigned char)source[p++];
            if (!c) return js_fail(s, SB_SCRIPT_SYNTAX, p - 1, "invalid source byte");
            if (c == '\n' || c == '\r') {
                if (c == '\r' && p < limit && source[p] == '\n') ++p;
                continue;
            }
            if (c >= 0x80) {
                --p;
                if (!utf8(s, &p, limit, &cp)) return false;
                if (cp == 0x2028 || cp == 0x2029) continue;
            } else if (c == 'x' || c == 'u') {
                bool braces = c == 'u' && p < limit && source[p] == '{';
                unsigned required = c == 'x' ? 2 : 4;
                unsigned digits = 0;
                cp = 0;
                if (braces) ++p;
                while (p < limit && (braces || digits < required)) {
                    int h = hex((unsigned char)source[p]);
                    if (h < 0) break;
                    if (cp > (0x10ffffu - (unsigned)h) / 16)
                        return js_fail(s, SB_SCRIPT_SYNTAX, p, "invalid Unicode escape");
                    cp = cp * 16 + (unsigned)h;
                    ++p;
                    ++digits;
                }
                if ((!braces && digits != required) ||
                    (braces && (!digits || p == limit || source[p] != '}')))
                    return js_fail(s, SB_SCRIPT_SYNTAX, p, "invalid escape");
                if (braces) ++p;
            } else {
                switch (c) {
                    case 'b': cp = 8; break;
                    case 'f': cp = 12; break;
                    case 'n': cp = 10; break;
                    case 'r': cp = 13; break;
                    case 't': cp = 9; break;
                    case 'v': cp = 11; break;
                    case '0':
                        if (p < limit && digit((unsigned char)source[p]))
                            return js_fail(s, SB_SCRIPT_SYNTAX, at, "legacy numeric escape");
                        cp = 0;
                        break;
                    default:
                        if (digit(c)) return js_fail(s, SB_SCRIPT_SYNTAX, at, "legacy numeric escape");
                        cp = c;
                        break;
                }
            }
        }
        if (cp <= 0xffff) {
            if (out && count >= capacity)
                return js_fail(s, SB_SCRIPT_SYNTAX, at, "invalid string token");
            if (out) out[count] = (uint16_t)cp;
            ++count;
        } else {
            if (out && (count > capacity || capacity - count < 2))
                return js_fail(s, SB_SCRIPT_SYNTAX, at, "invalid string token");
            cp -= 0x10000;
            if (out) { out[count] = (uint16_t)(0xd800 + (cp >> 10));
                       out[count + 1] = (uint16_t)(0xdc00 + (cp & 0x3ff)); }
            count += 2;
        }
    }
    return js_fail(s, SB_SCRIPT_SYNTAX, start, "unterminated string");
}

bool js_decode_string(js_state *s, js_token token, uint16_t *out) {
    if (!s->source || token.kind != JS_STRING || token.offset >= s->length ||
        token.length > s->length - token.offset || (token.units && !out))
        return js_fail(s, SB_SCRIPT_SYNTAX, token.offset, "invalid string token");
    size_t end, units;
    if (!string_literal(s, token.offset, token.offset + token.length, &end, &units,
                        out, token.units)) return false;
    if (end != token.offset + token.length || units != token.units)
        return js_fail(s, SB_SCRIPT_SYNTAX, token.offset, "invalid string token");
    return true;
}

/* Decimal digits with optional separators, charging cancellation during scans. */
static bool decimal_digits(js_state *s, size_t *at, size_t start, bool required) {
    const char *source = s->source;
    bool have = false;
    while (*at < s->length) {
        if (!((*at - start) % 64) && !js_poll_cancel(s, *at)) return false;
        unsigned char c = (unsigned char)source[*at];
        if (digit(c)) { have = true; ++*at; continue; }
        if (c == '_') {
            if (!have || *at + 1 >= s->length || !digit((unsigned char)source[*at + 1]))
                return js_fail(s, SB_SCRIPT_SYNTAX, start, "invalid numeric separator");
            have = false; ++*at; continue;
        }
        break;
    }
    if (required && !have) return js_fail(s, SB_SCRIPT_SYNTAX, start, "missing decimal digits");
    return true;
}
/* Returns true for a digit-starting decimal with dot or exponent. Prefix
 * scan is bounded and leaves radix/integer handling to the existing path. */
static bool is_float_literal(js_state *s, size_t start, bool *result) {
    size_t at = start;
    *result = s->source[at] == '.';
    if (*result) return true;
    if (s->source[at] == '0' && at + 1 < s->length &&
        (s->source[at + 1] == 'x' || s->source[at + 1] == 'X' ||
         s->source[at + 1] == 'o' || s->source[at + 1] == 'O' ||
         s->source[at + 1] == 'b' || s->source[at + 1] == 'B')) return true;
    while (at < s->length && (digit((unsigned char)s->source[at]) || s->source[at] == '_')) {
        if (!((at - start) % 64) && !js_poll_cancel(s, at)) return false;
        ++at;
    }
    *result = at < s->length && (s->source[at] == '.' || s->source[at] == 'e' || s->source[at] == 'E');
    return true;
}
static bool decimal_literal(js_state *s, size_t start, size_t *end, double *out) {
    const char *source = s->source;
    size_t p = start;
    if (source[p] != '.') {
        bool zero = source[p] == '0';
        if (!decimal_digits(s, &p, start, true)) return false;
        if (zero && p != start + 1) return js_fail(s, SB_SCRIPT_SYNTAX, start, "leading zero");
    }
    if (p < s->length && source[p] == '.') {
        ++p;
        if (!decimal_digits(s, &p, start, source[start] == '.')) return false;
    }
    if (p < s->length && (source[p] == 'e' || source[p] == 'E')) {
        ++p;
        if (p < s->length && (source[p] == '+' || source[p] == '-')) ++p;
        if (!decimal_digits(s, &p, start, true)) return false;
    }
    if (p < s->length && name_part((unsigned char)source[p]))
        return js_fail(s, SB_SCRIPT_SYNTAX, start, "invalid decimal literal");
    /* Every binary64 rounding midpoint has a terminating decimal expansion
     * within 768 significant digits. Retain 800 digits and one sticky digit
     * for any nonzero discarded tail; no decimal separator reaches strtod. */
    size_t span = p - start;
    if (span > (size_t)(INT64_MAX / 2 - 2048))
        return js_fail(s, SB_SCRIPT_LIMIT, start, "decimal literal too long");
    int64_t cap = (int64_t)span + 1024, exponent = 0;
    size_t significant = 0, kept = 0, fractional = 0, i = start;
    bool dot = false, started = false, sticky = false;
    char buffer[864];
    for (; i < p && source[i] != 'e' && source[i] != 'E'; ++i) {
        if (!((i - start) % 64) && !js_poll_cancel(s, i)) return false;
        char c = source[i];
        if (c == '.') { dot = true; continue; }
        if (c == '_') continue;
        if (dot) ++fractional;
        if (!started && c == '0') continue;
        started = true; ++significant;
        if (kept < 800) buffer[kept++] = c;
        else if (c != '0') sticky = true;
    }
    if (i < p) {
        ++i;
        bool negative = false;
        if (i < p && (source[i] == '+' || source[i] == '-')) negative = source[i++] == '-';
        for (; i < p; ++i) {
            if (!((i - start) % 64) && !js_poll_cancel(s, i)) return false;
            if (source[i] == '_') continue;
            int d = source[i] - '0';
            if (exponent > (cap - d) / 10) exponent = cap;
            else exponent = exponent * 10 + d;
        }
        if (negative) exponent = -exponent;
    }
    if (!started) buffer[kept++] = '0';
    else {
        if (sticky) buffer[kept++] = '1';
        exponent += (int64_t)significant - (int64_t)kept - (int64_t)fractional;
    }
    int n = snprintf(buffer + kept, sizeof buffer - kept, "e%lld", (long long)exponent);
    if (n < 0 || (size_t)n >= sizeof buffer - kept)
        return js_fail(s, SB_SCRIPT_LIMIT, start, "decimal conversion failed");
    char *tail;
    *out = strtod(buffer, &tail);
    if (tail != buffer + kept + (size_t)n)
        return js_fail(s, SB_SCRIPT_SYNTAX, start, "invalid decimal literal");
    *end = p;
    return true;
}

bool js_next(js_state *s, js_token *out) {
    const char *source = s->source;
    size_t length = s->length, p = s->cursor;
    bool line_before = false;
    while (p < length) {
        unsigned char c = (unsigned char)source[p];
        if (!c) return js_fail(s, SB_SCRIPT_SYNTAX, p, "invalid source byte");
        if (c >= 128) {
            size_t at = p;
            uint32_t cp;
            if (!utf8(s, &p, length, &cp)) return false;
            if (cp == 0x2028 || cp == 0x2029) { line_before = true; continue; }
            if (cp == 0xfeff || cp == 0x00a0) continue;
            return js_fail(s, SB_SCRIPT_SYNTAX, at, "unsupported source character");
        }
        if (space(c)) {
            if (c == '\n' || c == '\r') line_before = true;
            ++p;
            continue;
        }
        if (c == '/' && p + 1 < length && source[p + 1] == '/') {
            p += 2;
            while (p < length && source[p] != '\n' && source[p] != '\r') {
                uint32_t cp;
                if (!utf8(s, &p, length, &cp)) return false;
                if (cp == 0x2028 || cp == 0x2029) { line_before = true; break; }
            }
            continue;
        }
        if (c == '/' && p + 1 < length && source[p + 1] == '*') {
            size_t start = p;
            p += 2;
            while (p < length && !(source[p] == '*' && p + 1 < length && source[p + 1] == '/')) {
                uint32_t cp;
                if (!utf8(s, &p, length, &cp)) return false;
                if (cp == '\n' || cp == '\r' || cp == 0x2028 || cp == 0x2029)
                    line_before = true;
            }
            if (p == length) return js_fail(s, SB_SCRIPT_SYNTAX, start, "unterminated comment");
            p += 2;
            continue;
        }
        break;
    }

    *out = (js_token){.kind = JS_EOF, .offset = p, .line_before = line_before};
    if (p == length) { s->cursor = p; return true; }
    unsigned char c = (unsigned char)source[p];
    size_t start = p++;
    if (c == '\'' || c == '"') {
        if (!string_literal(s, start, length, &p, &out->units, NULL, 0)) return false;
        out->kind = JS_STRING;
    } else if (name_start(c)) {
        while (p < length && name_part((unsigned char)source[p])) ++p;
        size_t n = p - start;
        const char *word = source + start;
        if (word_is(word, n, "let")) out->kind = JS_LET;
        else if (word_is(word, n, "const")) out->kind = JS_CONST;
        else if (word_is(word, n, "true")) out->kind = JS_TRUE;
        else if (word_is(word, n, "false")) out->kind = JS_FALSE;
        else if (word_is(word, n, "null")) out->kind = JS_NULL;
        else if (word_is(word, n, "if")) out->kind = JS_IF;
        else if (word_is(word, n, "else")) out->kind = JS_ELSE;
        else if (word_is(word, n, "while")) out->kind = JS_WHILE;
        else if (word_is(word, n, "for")) out->kind = JS_FOR;
        else if (word_is(word, n, "do")) out->kind = JS_DO;
        else if (word_is(word, n, "break")) out->kind = JS_BREAK;
        else if (word_is(word, n, "continue")) out->kind = JS_CONTINUE;
        else if (word_is(word, n, "function")) out->kind = JS_FUNCTION;
        else if (word_is(word, n, "return")) out->kind = JS_RETURN;
        else if (word_is(word, n, "try")) out->kind = JS_TRY;
        else if (word_is(word, n, "catch")) out->kind = JS_CATCH;
        else if (word_is(word, n, "throw")) out->kind = JS_THROW;
        else if (word_is(word, n, "typeof")) out->kind = JS_TYPEOF;
        else if (word_is(word, n, "void")) out->kind = JS_VOID;
        else if (reserved(word, n)) return js_fail(s, SB_SCRIPT_SYNTAX, start, "reserved word");
        else out->kind = JS_NAME;
    } else if (digit(c) || (c == '.' && p < length && digit((unsigned char)source[p]))) {
        bool floating;
        if (!is_float_literal(s, start, &floating)) return false;
        if (floating) {
            if (!decimal_literal(s, start, &p, &out->number)) return false;
            out->kind = JS_NUMBER;
        } else {
            uint64_t value = c - '0';
            unsigned base = 10;
            if (c == '0' && p < length) {
                unsigned char prefix = (unsigned char)source[p];
                if (prefix == 'x' || prefix == 'X') base = 16;
                else if (prefix == 'o' || prefix == 'O') base = 8;
                else if (prefix == 'b' || prefix == 'B') base = 2;
            }
            if (base != 10) ++p;
            size_t first = p;
            bool have_digit = base == 10;
            while (p < length) {
                if (base != 10 && (p - first) % 64 == 0 && !js_poll_cancel(s, p)) return false;
                unsigned char next = (unsigned char)source[p];
                if (next == '_') {
                    int following = p + 1 < length ? hex((unsigned char)source[p + 1]) : -1;
                    if (!have_digit || (base == 10 && c == '0') || following < 0 ||
                        (unsigned)following >= base)
                        return js_fail(s, SB_SCRIPT_SYNTAX, start, "invalid numeric separator");
                    ++p;
                    have_digit = false;
                    continue;
                }
                int d = hex(next);
                if (d < 0 || (unsigned)d >= base) break;
                if (base == 10 && c == '0')
                    return js_fail(s, SB_SCRIPT_SYNTAX, start, "leading zero");
                if (value > (UINT64_C(9007199254740991) - (unsigned)d) / base)
                    return js_fail(s, SB_SCRIPT_SYNTAX, start, "integer out of range");
                value = value * base + (unsigned)d;
                have_digit = true;
                ++p;
            }
            if (!have_digit) return js_fail(s, SB_SCRIPT_SYNTAX, start, "missing radix digits");
            if (p < length && (name_part((unsigned char)source[p]) || source[p] == '.'))
                return js_fail(s, SB_SCRIPT_SYNTAX, start, "invalid integer literal");
            out->kind = JS_NUMBER;
            out->number = (double)value;
        }
    } else {
        switch (c) {
            case ';': out->kind = JS_SEMI; break;
            case ',': out->kind = JS_COMMA; break;
            case '.': out->kind = JS_DOT; break;
            case '(': out->kind = JS_LPAREN; break;
            case ')': out->kind = JS_RPAREN; break;
            case '[': out->kind = JS_LBRACKET; break;
            case ']': out->kind = JS_RBRACKET; break;
            case '{': out->kind = JS_LBRACE; break;
            case '}': out->kind = JS_RBRACE; break;
            case ':': out->kind = JS_COLON; break;
            case '?':
                if (p < length && source[p] == '?') {
                    ++p;
                    if (p < length && source[p] == '=') { ++p; out->kind = JS_COALESCE_ASSIGN; }
                    else out->kind = JS_COALESCE;
                } else out->kind = JS_QUESTION;
                break;
            case '~': out->kind = JS_BIT_NOT; break;
            case '&': case '|': case '^':
                if (c != '^' && p < length && source[p] == (char)c) {
                    ++p;
                    if (p < length && source[p] == '=') {
                        ++p;
                        out->kind = c == '&' ? JS_AND_ASSIGN : JS_OR_ASSIGN;
                    } else out->kind = c == '&' ? JS_AND : JS_OR;
                } else if (p < length && source[p] == '=') {
                    ++p;
                    out->kind = c == '&' ? JS_BIT_AND_ASSIGN : c == '|' ? JS_BIT_OR_ASSIGN : JS_BIT_XOR_ASSIGN;
                } else out->kind = c == '&' ? JS_BIT_AND : c == '|' ? JS_BIT_OR : JS_BIT_XOR;
                break;
            case '+': case '-': case '*': case '/': case '%':
                if (p < length && source[p] == (char)c && (c == '+' || c == '-')) {
                    ++p;
                    out->kind = c == '+' ? JS_INCREMENT : JS_DECREMENT;
                } else if (p < length && source[p] == '*' && c == '*') {
                    ++p;
                    if (p < length && source[p] == '=') { ++p; out->kind = JS_POWER_ASSIGN; }
                    else out->kind = JS_POWER;
                } else if (p < length && source[p] == '=') {
                    ++p;
                    out->kind = c == '+' ? JS_ADD_ASSIGN : c == '-' ? JS_SUB_ASSIGN :
                                c == '*' ? JS_MUL_ASSIGN : c == '/' ? JS_DIV_ASSIGN : JS_REM_ASSIGN;
                } else out->kind = c == '+' ? JS_PLUS : c == '-' ? JS_MINUS :
                                   c == '*' ? JS_STAR : c == '/' ? JS_SLASH : JS_PERCENT;
                break;
            case '=': case '!':
                if (p < length && source[p] == '=') {
                    if (p + 1 >= length || source[p + 1] != '=')
                        return js_fail(s, SB_SCRIPT_SYNTAX, start, "unsupported operator");
                    p += 2;
                    out->kind = c == '=' ? JS_EQ : JS_NE;
                } else out->kind = c == '=' ? JS_ASSIGN : JS_BANG;
                break;
            case '<': case '>':
                if (p < length && source[p] == (char)c) {
                    ++p;
                    bool unsigned_shift = c == '>' && p < length && source[p] == '>';
                    if (unsigned_shift) ++p;
                    bool assignment = p < length && source[p] == '=';
                    if (assignment) ++p;
                    out->kind = c == '<' ? (assignment ? JS_LSHIFT_ASSIGN : JS_LSHIFT)
                        : unsigned_shift ? (assignment ? JS_URSHIFT_ASSIGN : JS_URSHIFT)
                        : (assignment ? JS_RSHIFT_ASSIGN : JS_RSHIFT);
                } else if (p < length && source[p] == '=') {
                    ++p;
                    out->kind = c == '<' ? JS_LE : JS_GE;
                } else out->kind = c == '<' ? JS_LT : JS_GT;
                break;
            default: return js_fail(s, SB_SCRIPT_SYNTAX, start, "unsupported character");
        }
    }
    out->length = p - start;
    s->cursor = p;
    return true;
}
