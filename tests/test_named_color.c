#include "css/color.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* The pinned upstream WPT contains 147 opaque CSS names in its explicit RGB
 * computation cases; it omits rebeccapurple. Read those
 * bounded data lines only; no test fixture script is executed. */
static void wpt_colors(const char *path) {
    FILE *f = fopen(path, "rb");
    assert(f);
    char line[512], previous[32] = "";
    size_t bytes = 0, count = 0;
    while (fgets(line, sizeof line, f)) {
        size_t length = strlen(line);
        bytes += length;
        assert(bytes <= 65536 && (strchr(line, '\n') || feof(f)));
        if (!strstr(line, "\"Keyword should parse properly\"")) continue;
        if (strstr(line, "[\"transparent\",")) continue;
        char name[32], mixed[32];
        unsigned red, green, blue;
        int consumed = 0;
        int fields = sscanf(line, " [\"%31[a-z]\", \"rgb(%u, %u, %u)\", "
                                  "\"Keyword should parse properly\"], %n",
                            name, &red, &green, &blue, &consumed);
        assert(fields == 4 && consumed > 0 && !line[consumed]);
        assert(red <= 255 && green <= 255 && blue <= 255);
        assert(strcmp(previous, name) < 0); /* unique, ordered upstream cases */
        strcpy(previous, name);
        int expected = (int)((red << 16) | (green << 8) | blue), value = -1;
        assert(sb_css_named_color(name, &value) && value == expected);
        size_t n = strlen(name);
        for (size_t i = 0; i <= n; ++i) {
            char c = name[i];
            mixed[i] = i % 2 == 0 && c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
        }
        value = -1;
        assert(sb_css_named_color(mixed, &value) && value == expected);
        ++count;
    }
    int failed = ferror(f);
    int closed = fclose(f);
    assert(!failed && !closed && count == 147);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    wpt_colors(argv[1]);
    int value = -1;
    assert(sb_css_named_color("rebeccapurple", &value) && value == 0x663399);
    assert(sb_css_named_color("ReBeccAPurPLe", &value) && value == 0x663399);
    const char *invalid[] = {"", "red ", " red", "redd", "dark", "darkbluex", "#ff0000",
                             "transparent", "currentColor", "rebeccapurplex", "\xc3\x89red"};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        value = 123;
        assert(!sb_css_named_color(invalid[i], &value) && value == 123);
    }
    value = 123;
    assert(!sb_css_named_color(NULL, &value) && value == 123);
    assert(!sb_css_named_color("red", NULL));
    puts("named colors passed");
    return 0;
}
