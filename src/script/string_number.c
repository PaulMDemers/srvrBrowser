#include "program.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

bool js_ecma_whitespace(uint16_t c) {
    return (c >= 0x09 && c <= 0x0d) || c == 0x20 || c == 0xa0 || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 ||
           c == 0x202f || c == 0x205f || c == 0x3000 || c == 0xfeff;
}

static int decimal(uint16_t c) { return c >= '0' && c <= '9' ? c - '0' : -1; }
static int hex_digit(uint16_t c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool js_string_number(program *p, const js_string *s, size_t offset, double *out) {
    const uint16_t *u = s->units;
    size_t length = s->length;
    *out = NAN;
    for (size_t i = 0; i < length; ++i)
        if (i % 64 == 0 && !js_step(&p->s, offset)) return false;
    size_t first = 0, end = length;
    while (first < end && js_ecma_whitespace(u[first])) ++first;
    while (end > first && js_ecma_whitespace(u[end - 1])) --end;
    if (first == end) { *out = 0.0; return true; }

    size_t at = first;
    bool negative = false, signed_value = false;
    if (u[at] == '+' || u[at] == '-') {
        negative = u[at] == '-'; signed_value = true; ++at;
    }
    static const char infinity[] = "Infinity";
    if (end - at == sizeof infinity - 1) {
        size_t i = 0;
        while (i < sizeof infinity - 1 && u[at + i] == (unsigned char)infinity[i]) ++i;
        if (i == sizeof infinity - 1) { *out = negative ? -INFINITY : INFINITY; return true; }
    }
    if (at == end) return true;

    unsigned base_bits = 0;
    if (!signed_value && end - at >= 2 && u[at] == '0') {
        uint16_t prefix = u[at + 1];
        if (prefix == 'x' || prefix == 'X') base_bits = 4;
        else if (prefix == 'o' || prefix == 'O') base_bits = 3;
        else if (prefix == 'b' || prefix == 'B') base_bits = 1;
        if (base_bits) at += 2;
    }
    size_t digits_start = at, dot = end, exponent_at = end;
    if (base_bits) {
        if (at == end) return true;
        for (; at < end; ++at) {
            int d = hex_digit(u[at]);
            if (d < 0 || (unsigned)d >= (1u << base_bits)) return true;
        }
    } else {
        while (at < end && decimal(u[at]) >= 0) ++at;
        size_t before = at - digits_start;
        if (at < end && u[at] == '.') {
            dot = at++;
            while (at < end && decimal(u[at]) >= 0) ++at;
        }
        if (!before && (dot == end || at == dot + 1)) return true;
        if (at < end && (u[at] == 'e' || u[at] == 'E')) {
            exponent_at = at++;
            if (at < end && (u[at] == '+' || u[at] == '-')) ++at;
            size_t start = at;
            while (at < end && decimal(u[at]) >= 0) ++at;
            if (start == at) return true;
        }
        if (at != end) return true;
    }
    if (length > SIZE_MAX - 64) return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "memory limit exceeded");
    size_t bytes = length + 64;
    char *buffer = js_reserve(p, bytes, 1, offset);
    if (!buffer) return false;
    size_t n = 0;
    if (negative) buffer[n++] = '-';
    if (base_bits) {
        static const char hex[] = "0123456789abcdef";
        buffer[n++] = '0'; buffer[n++] = 'x';
        size_t digits = end - digits_start;
        unsigned group = (unsigned)((digits % 4) * base_bits % 4);
        if (!group) group = 4;
        unsigned acc = 0, bits = 0;
        for (size_t i = digits_start; i < end; ++i) {
            acc = (acc << base_bits) | (unsigned)hex_digit(u[i]);
            bits += base_bits;
            while (bits >= group) {
                bits -= group;
                buffer[n++] = hex[(acc >> bits) & ((1u << group) - 1)];
                acc &= (1u << bits) - 1;
                group = 4;
            }
        }
        buffer[n++] = 'p'; buffer[n++] = '0';
    } else {
        size_t mantissa_end = exponent_at;
        for (size_t i = digits_start; i < mantissa_end; ++i)
            if (u[i] != '.') buffer[n++] = (char)u[i];
        if (length > (size_t)(INT64_MAX / 2 - 1024)) {
            free(buffer); p->live_bytes -= bytes;
            return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "number conversion limit exceeded");
        }
        int64_t cap = (int64_t)length + 1024;
        int64_t exp = 0;
        if (exponent_at < end) {
            size_t i = exponent_at + 1;
            bool minus = false;
            if (u[i] == '+' || u[i] == '-') { minus = u[i] == '-'; ++i; }
            for (; i < end; ++i) {
                int d = decimal(u[i]);
                if (exp > (cap - d) / 10) exp = cap;
                else exp = exp * 10 + d;
            }
            if (minus) exp = -exp;
        }
        if (dot != end) {
            size_t fraction = mantissa_end - dot - 1;
            exp -= (int64_t)fraction;
        }
        int written = snprintf(buffer + n, bytes - n, "e%lld", (long long)exp);
        if (written < 0 || (size_t)written >= bytes - n) {
            free(buffer); p->live_bytes -= bytes;
            return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "number conversion failed");
        }
        n += (size_t)written;
    }
    buffer[n] = '\0';
    *out = strtod(buffer, NULL);
    free(buffer);
    p->live_bytes -= bytes;
    return true;
}
