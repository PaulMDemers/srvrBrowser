#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics metrics(void *ctx, int size, const char *text) {
    int width = 0;
    (void)ctx;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if ((*p & 0xc0) == 0x80)
            continue;
        width += *p == ' ' ? 2 : *p >= 0x80 ? 7 : 3;
    }
    return (sb_metrics){width, size == 20 ? 15 : 12, size == 20 ? 5 : 4};
}
static int hook_advance(int size, const char *text, size_t bytes) {
    (void)size;
    (void)text;
    return bytes == 0 ? 0 : bytes >= 3 ? 12 : 7;
}
static size_t hook_caret(int size, const char *text, int x) {
    (void)size;
    (void)text;
    (void)x;
    return 1; /* valid UTF-8 boundary inside a composed cluster */
}
static int unavailable_advance(int size, const char *text, size_t bytes) {
    (void)size;
    (void)text;
    (void)bytes;
    return -1;
}
static size_t unavailable_caret(int size, const char *text, int x) {
    (void)size;
    (void)text;
    (void)x;
    return SIZE_MAX;
}
static void assert_slice(sb_view *v, const char *expected) {
    size_t n;
    const char *slice = sb_view_selection(v, &n);
    assert(slice && n == strlen(expected) && !memcmp(slice, expected, n));
}
int main(void) {
    sb_view v = {0};
    char text[] = "A\xc3\xa9 Z foo FOO\nend";
    sb_command commands[] = {{.op = SB_PUSH_CLIP, .x = 0, .y = 0, .w = 100, .h = 100},
                             {.op = SB_TEXT,
                              .x = 0,
                              .y = 0,
                              .w = 17,
                              .h = 16,
                              .font_size = 16,
                              .text = "A\xc3\xa9 Z ",
                              .text_offset = 0},
                             {.op = SB_TEXT,
                              .x = 17,
                              .y = 0,
                              .w = 11,
                              .h = 16,
                              .font_size = 16,
                              .text = "foo ",
                              .text_offset = 6},
                             {.op = SB_TEXT,
                              .x = 0,
                              .y = 20,
                              .w = 9,
                              .h = 16,
                              .font_size = 16,
                              .text = "FOO",
                              .text_offset = 10},
                             {.op = SB_TEXT,
                              .x = 0,
                              .y = 40,
                              .w = 9,
                              .h = 16,
                              .font_size = 16,
                              .text = "end",
                              .text_offset = 14},
                             {.op = SB_POP_CLIP}};
    v.measure = metrics;
    v.layout.plain_text = text;
    v.layout.text_length = strlen(text);
    v.layout.width = 100;
    v.layout.height = 100;
    v.layout.commands = commands;
    v.layout.count = sizeof(commands) / sizeof(commands[0]);
    assert(!strcmp(sb_view_text(&v), text));
    assert(!sb_view_select(&v, 1, 3));
    assert_slice(&v, "\xc3\xa9");
    assert(sb_view_select(&v, 2, 3) == -1);
    assert_slice(&v, "\xc3\xa9");
    assert(sb_view_select(&v, 0, strlen(text) + 1) == -1);
    assert(!sb_view_select(&v, 3, 1));
    assert_slice(&v, "\xc3\xa9");
    assert(sb_view_caret_at(&v, 0, 0) == 0);
    assert(sb_view_caret_at(&v, 5, 0) == 1);
    assert(sb_view_caret_at(&v, 9, 0) == 3);
    assert(sb_view_caret_at(&v, 4, 20) == 11);
    assert(sb_text_advance(&v, &commands[1], 3) == 10);
    assert(sb_text_advance(&v, &commands[1], 100) == -1);
    assert(sb_text_advance(&v, &commands[1], 2) == -1);
    assert(!sb_view_select(&v, 0, 0));
    assert(sb_view_find(&v, "z foo", 0) == 1);
    assert_slice(&v, "Z foo");
    assert(sb_view_selection_y(&v) == 0);
    assert(sb_view_find(&v, "foo", 0) == 1);
    assert_slice(&v, "FOO");
    assert(sb_view_selection_y(&v) == 20);
    assert(sb_view_find(&v, "foo", 0) == 1);
    assert_slice(&v, "foo");
    assert(sb_view_find(&v, "foo", SB_FIND_REVERSE) == 1);
    assert_slice(&v, "FOO");
    assert(sb_view_find(&v, "foo", SB_FIND_MATCH_CASE) == 1);
    assert_slice(&v, "foo");
    assert(sb_view_find(&v, "FOO", SB_FIND_MATCH_CASE) == 1);
    assert_slice(&v, "FOO");
    assert(sb_view_find(&v, "fOo", SB_FIND_MATCH_CASE) == 0);
    assert_slice(&v, "FOO");
    assert(sb_view_find(&v, "absent", 0) == 0);
    assert_slice(&v, "FOO");
    assert(sb_view_find(&v, "\xa9", 0) == 0);
    assert_slice(&v, "FOO");
    commands[0].w = 10;
    assert(sb_view_caret_at(&v, 100, 0) == 3);
    commands[0].w = 0;
    assert(sb_view_caret_at(&v, 0, 0) == SIZE_MAX);
    {
        char combined[] = "a\xcc\x81"
                          "b";
        unsigned char graphemes[] = {1, 0, 0, 1, 1};
        sb_command run = {.op = SB_TEXT,
                          .x = 0,
                          .y = 0,
                          .w = 20,
                          .h = 16,
                          .font_size = 16,
                          .text = combined,
                          .text_offset = 0};
        sb_view shaped = {0};
        shaped.measure = metrics;
        shaped.layout.plain_text = combined;
        shaped.layout.text_length = strlen(combined);
        shaped.layout.graphemes = graphemes;
        shaped.layout.width = 20;
        shaped.layout.height = 16;
        shaped.layout.commands = &run;
        shaped.layout.count = 1;
        shaped.run_advance = hook_advance;
        shaped.run_caret = hook_caret;
        assert(sb_view_select(&shaped, 0, 1) == -1);
        assert(!sb_view_select(&shaped, 0, 3));
        assert_slice(&shaped, "a\xcc\x81");
        assert(sb_view_find(&shaped, "a", 0) == 0);
        assert_slice(&shaped, "a\xcc\x81");
        assert(sb_view_find(&shaped, "\xcc\x81", 0) == 0);
        assert(sb_view_find(&shaped, "a\xcc\x81", 0) == 1);
        assert(sb_text_advance(&shaped, &run, 3) == 12);
        assert(sb_view_caret_at(&shaped, 1, 0) == 0);
        assert(sb_view_caret_at(&shaped, 9, 0) == 3);
        shaped.run_advance = unavailable_advance;
        shaped.run_caret = unavailable_caret;
        assert(sb_text_advance(&shaped, &run, 3) == 10);
        assert(sb_view_caret_at(&shaped, 4, 0) == 0);
        {
            sb_command split[] = {{.op = SB_TEXT,
                                   .x = 0,
                                   .y = 0,
                                   .w = 5,
                                   .h = 16,
                                   .font_size = 16,
                                   .text = "a",
                                   .text_offset = 0},
                                  {.op = SB_TEXT,
                                   .x = 5,
                                   .y = 0,
                                   .w = 15,
                                   .h = 16,
                                   .font_size = 16,
                                   .text = "\xcc\x81"
                                           "b",
                                   .text_offset = 1}};
            shaped.layout.commands = split;
            shaped.layout.count = 2;
            for (int x = 0; x < 20; x++) {
                size_t caret = sb_view_caret_at(&shaped, x, 0);
                assert(caret <= strlen(combined) && graphemes[caret]);
            }
            shaped.layout.commands = &run;
            shaped.layout.count = 1;
        }
        shaped.layout.graphemes = NULL;
        assert(!sb_view_select(&shaped, 0, 1));
        assert(sb_view_find(&shaped, "a", 0) == 1);
    }
    {
        char tape[] = "word secret word\nline";
        sb_command runs[] = {
            {.op = SB_TEXT, .text = "word", .text_offset = 0, .y = 0, .fully_clipped = true},
            {.op = SB_TEXT, .text = "secret", .text_offset = 5, .y = 10, .fully_clipped = true},
            {.op = SB_TEXT, .text = "word", .text_offset = 12, .y = 20},
            {.op = SB_TEXT, .text = "line", .text_offset = 17, .y = 40}};
        sb_view clipped = {0};
        clipped.layout.plain_text = tape;
        clipped.layout.text_length = strlen(tape);
        clipped.layout.commands = runs;
        clipped.layout.count = sizeof(runs) / sizeof(runs[0]);
        assert(!sb_view_select(&clipped, 0, 4));
        assert(sb_view_selection_y(&clipped) == -1);
        assert(sb_view_find(&clipped, "word", 0) == 1 && clipped.anchor == 12);
        assert(sb_view_selection_y(&clipped) == 20);
        assert(sb_view_find(&clipped, "word", SB_FIND_REVERSE) == 1 && clipped.anchor == 12);
        assert(sb_view_find(&clipped, "secret", 0) == 0 && clipped.anchor == 12);
        assert(sb_view_find(&clipped, "word secret word", 0) == 0 && clipped.anchor == 12);
        assert(sb_view_find(&clipped, "word\nline", 0) == 1 && clipped.anchor == 12);
        assert(!sb_view_select(&clipped, 0, strlen(tape)));
        assert_slice(&clipped, tape);
        assert(sb_view_selection_y(&clipped) == 20);
        runs[0].fully_clipped = false;
        assert(!sb_view_select(&clipped, 0, 0));
        assert(sb_view_find(&clipped, "word", 0) == 1 && clipped.anchor == 0);
        assert(sb_view_find(&clipped, "word", 0) == 1 && clipped.anchor == 12);
        assert(sb_view_find(&clipped, "word", SB_FIND_REVERSE) == 1 && clipped.anchor == 0);
        clipped.layout.commands = NULL;
        assert(!sb_view_select(&clipped, 0, 0));
        assert(sb_view_find(&clipped, "secret", 0) == 1 && clipped.anchor == 5);
        assert(sb_view_selection_y(&clipped) == -1);
    }
    {
        char long_text[401], query[301];
        sb_view bounded = {0};
        sb_command run = {.op = SB_TEXT, .text = long_text, .font_size = 16};
        memset(long_text, 'a', 400);
        long_text[400] = 0;
        memset(query, 'a', 300);
        query[300] = 0;
        bounded.measure = metrics;
        bounded.layout.plain_text = long_text;
        bounded.layout.text_length = 400;
        assert(sb_text_advance(&bounded, &run, 400) == 1200);
        assert(sb_text_advance(&bounded, &run, 300) == -1);
        assert(sb_view_find(&bounded, query, 0) == 0);
        bounded.limits.memory_bytes = 4096;
        assert(sb_text_advance(&bounded, &run, 300) == 900);
        assert(sb_view_find(&bounded, query, 0) == 1);
        assert_slice(&bounded, query);
    }
    {
        const char *html = "<p>Hello <span>world</span> \xc3\xa9 foo</p><p>FOO end</p>";
        sb_view *real = sb_view_create(metrics, NULL, NULL);
        assert(real && !sb_view_load_html(real, html, strlen(html)) && !sb_view_layout(real, 100));
        assert(sb_view_find(real, "world \xc3\xa9", 0) == 1);
        assert_slice(real, "world \xc3\xa9");
        assert(!sb_view_layout(real, 20));
        assert_slice(real, "world \xc3\xa9");
        assert(!sb_view_select(real, 0, 0));
        assert(sb_view_find(real, "world \xc3\xa9", 0) == 1);
        assert_slice(real, "world \xc3\xa9");
        assert(sb_view_selection_y(real) >= 0);
        assert(sb_view_load_html(real, NULL, 1) == -1);
        assert_slice(real, "world \xc3\xa9");
        assert(!sb_view_load_html(real, "<p>new</p>", 10));
        assert(!sb_view_selection(real, NULL));
        sb_view_destroy(real);
    }
    puts("selection checks passed");
    return 0;
}
