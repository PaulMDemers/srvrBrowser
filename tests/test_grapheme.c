#include "core/grapheme.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static size_t encode(uint32_t c, unsigned char *out) {
    assert(c <= 0x10ffff && !(c >= 0xd800 && c <= 0xdfff));
    if (c < 0x80) { out[0] = (unsigned char)c; return 1; }
    if (c < 0x800) {
        out[0] = (unsigned char)(0xc0 | (c >> 6));
        out[1] = (unsigned char)(0x80 | (c & 63));
        return 2;
    }
    if (c < 0x10000) {
        out[0] = (unsigned char)(0xe0 | (c >> 12));
        out[1] = (unsigned char)(0x80 | ((c >> 6) & 63));
        out[2] = (unsigned char)(0x80 | (c & 63));
        return 3;
    }
    out[0] = (unsigned char)(0xf0 | (c >> 18));
    out[1] = (unsigned char)(0x80 | ((c >> 12) & 63));
    out[2] = (unsigned char)(0x80 | ((c >> 6) & 63));
    out[3] = (unsigned char)(0x80 | (c & 63));
    return 4;
}

static void fixture(const char *path) {
    FILE *f = fopen(path, "rb");
    assert(f);
    char line[8192];
    size_t cases = 0, line_number = 0;
    while (fgets(line, sizeof line, f)) {
        ++line_number;
        size_t line_length = strlen(line);
        assert(line_length && (line[line_length - 1] == '\n' || feof(f)));
        char *comment = strchr(line, '#');
        if (comment) *comment = 0;
        char *p = line;
        while (space((unsigned char)*p)) ++p;
        if (!*p) continue;
        unsigned char bytes[8192], expected[8193] = {0}, actual[8193];
        size_t length = 0;
        int marker = 1, scalars = 0;
        while (*p) {
            while (space((unsigned char)*p)) ++p;
            if (!*p) break;
            if (marker) {
                assert((unsigned char)p[0] == 0xc3 &&
                       ((unsigned char)p[1] == 0xb7 || (unsigned char)p[1] == 0x97));
                expected[length] = (unsigned char)((unsigned char)p[1] == 0xb7);
                p += 2;
                marker = 0;
            } else {
                char *end;
                unsigned long scalar = strtoul(p, &end, 16);
                assert(end != p && scalar <= 0x10ffff && length + 4 <= sizeof bytes);
                length += encode((uint32_t)scalar, bytes + length);
                ++scalars;
                p = end;
                marker = 1;
            }
            assert(!*p || space((unsigned char)*p));
        }
        assert(!marker && scalars && expected[0] && expected[length]);
        memset(actual, 0xa5, sizeof actual);
        assert(!sb_grapheme_boundaries((const char *)bytes, length, actual));
        for (size_t i = 0; i <= length; ++i) {
            if (actual[i] != expected[i]) {
                fprintf(stderr, "GraphemeBreakTest line %zu byte %zu: got %u, expected %u\n",
                        line_number, i, actual[i], expected[i]);
                abort();
            }
        }
        ++cases;
    }
    assert(!ferror(f) && !fclose(f));
    assert(cases == 1093);
}

static void invalid(void) {
    static const struct { const char *s; size_t n; } cases[] = {
        {"\x80", 1}, {"\xc0\x80", 2}, {"\xc1\xbf", 2},
        {"\xc2", 1}, {"\xe0\x80\x80", 3}, {"\xe2\x82", 2},
        {"\xed\xa0\x80", 3}, {"\xed\xbf\xbf", 3},
        {"\xf0\x80\x80\x80", 4}, {"\xf0\x90\x80", 3},
        {"\xf4\x90\x80\x80", 4}, {"\xf5\x80\x80\x80", 4},
        {"\xe2\x28\xa1", 3}, {"\xff", 1}
    };
    unsigned char map[16];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        assert(sb_grapheme_boundaries(cases[i].s, cases[i].n, map) == -1);
    assert(sb_grapheme_boundaries(NULL, 1, map) == -1);
    assert(sb_grapheme_boundaries(NULL, 0, map) == 0 && map[0] == 1);
    assert(sb_grapheme_boundaries("a", 1, NULL) == -1);
    const char nul[] = {'a', 0, 'b'};
    assert(!sb_grapheme_boundaries(nul, sizeof nul, map));
    assert(map[0] == 1 && map[1] == 1 && map[2] == 1 && map[3] == 1);
}

static void stress(void) {
    const size_t count = 10000;
    unsigned char *text = malloc(4 * count + 1), *map = malloc(4 * count + 2);
    assert(text && map);
    text[0] = 'a';
    for (size_t i = 0; i < count; ++i) {
        text[1 + 2 * i] = 0xcc;
        text[2 + 2 * i] = 0x81;
    }
    size_t length = 1 + 2 * count;
    assert(!sb_grapheme_boundaries((const char *)text, length, map));
    assert(map[0] == 1 && map[length] == 1);
    for (size_t i = 1; i < length; ++i) assert(map[i] == 0);
    for (size_t i = 0; i < count; ++i) encode(0x1f1e6, text + 4 * i);
    length = 4 * count;
    assert(!sb_grapheme_boundaries((const char *)text, length, map));
    for (size_t i = 0; i <= length; ++i)
        assert(map[i] == (unsigned char)(i == length || i % 8 == 0));
    free(map);
    free(text);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    fixture(argv[1]);
    invalid();
    stress();
    puts("Unicode 16 grapheme checks passed (1093 cases)");
    return 0;
}
