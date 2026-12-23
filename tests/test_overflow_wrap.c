#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { size_t bytes; int fail_prefix, failed; } measured;
static int fail_boundaries(const char *text, size_t length, unsigned char *boundaries) {
    (void)text; (void)length; (void)boundaries;
    return -1;
}
static sb_metrics measure(void *context, int size, const char *text) {
    measured *m = context;
    size_t n = strlen(text), glyphs = 0;
    m->bytes += n;
    if (m->fail_prefix && n > 0 && n < 10) {
        m->failed = 1;
        return (sb_metrics){-1, size, 0};
    }
    for (size_t i = 0; i < n; ++i)
        if (((unsigned char)text[i] & 0xc0) != 0x80) ++glyphs;
    assert(glyphs <= (size_t)INT32_MAX / 5);
    return (sb_metrics){(int)glyphs * 5, size, 0};
}
static sb_view *page(measured *m, const char *html, int width) {
    sb_view *v = sb_view_create(measure, m, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, width));
    return v;
}
static const sb_command *at(const sb_view *v, size_t offset) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && c->text && c->text_offset != SIZE_MAX &&
            offset >= c->text_offset && offset - c->text_offset < strlen(c->text)) return c;
    }
    assert(!"text offset has no run");
    return NULL;
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"node not found");
    return 0;
}
static void slice(sb_view *v, const char *expected) {
    size_t n = 0;
    const char *value = sb_view_selection(v, &n);
    assert(value && n == strlen(expected) && !memcmp(value, expected, n));
}
static void splitting(const char *property) {
    char html[512];
    int n = snprintf(html, sizeof html,
                     "<style>html,body,p{margin:0;padding:0}"
                     "p{font-size:20px;line-height:30px;%s}</style>"
                     "<p>abcdefghij</p>", property);
    assert(n > 0 && (size_t)n < sizeof html);
    measured m = {0};
    sb_view *v = page(&m, html, 20);
    assert(!strcmp(sb_view_text(v), "abcdefghij"));
    for (size_t i = 0; i < 10; ++i) {
        const sb_command *c = at(v, i);
        assert(c->y == 5 + (int)(i / 4) * 30);
        assert(c->w <= 20);
    }
    sb_view_destroy(v);
}
int main(void) {
    const char *base = "<style>html,body,p{margin:0;padding:0}"
                       "p{font-size:20px;line-height:20px}</style><p>abcdefghij</p>";
    measured m = {0};
    sb_view *v = page(&m, base, 20);
    assert(at(v, 0) == at(v, 9)); /* normal remains unbroken */
    sb_view_destroy(v);
    splitting("overflow-wrap:break-word");
    splitting("overflow-wrap:anywhere");
    splitting("word-wrap:break-word");

    const char *markup = "<style>html,body,p{margin:0;padding:0}"
                         "p{font-size:20px;line-height:20px;overflow-wrap:anywhere}"
                         "span{color:#123456}</style>"
                         "<p><a id=link href='#x'>ab<span>cde</span>fghij</a></p>";
    v = page(&m, markup, 20);
    assert(!strcmp(sb_view_text(v), "abcdefghij"));
    const sb_command *first = at(v, 0), *fourth = at(v, 3), *last = at(v, 9);
    assert(first->y == fourth->y && last->y == first->y + 40);
    assert(sb_view_link_at(v, last->x + 1, last->y + 1) == by_id(v, "link"));
    assert(sb_view_find(v, "cdefgh", 0) == 1);
    slice(v, "cdefgh");
    assert(!sb_view_select(v, 9, 2));
    slice(v, "cdefghi");
    assert(sb_view_caret_at(v, last->x, last->y + 1) == last->text_offset);
    sb_command *old = v->layout.commands;
    size_t used = v->used;
    sb_limits limits = v->limits;
    v->limits.commands = 0;
    assert(sb_view_layout(v, 15) == -1);
    assert(v->layout.commands == old && v->layout.width == 20 && v->used == used);
    slice(v, "cdefghi");
    v->limits = limits;
    sb_view_destroy(v);

    /* A whole word first moves to a fresh line; only then may it split. */
    v = page(&m, "<style>html,body,p{margin:0;padding:0}"
                 "p{font-size:20px;line-height:20px;overflow-wrap:anywhere}</style>"
                 "<p>A abcdef</p>", 20);
    const char *plain = sb_view_text(v);
    const char *word = strstr(plain, "abcdef");
    assert(word);
    size_t start = (size_t)(word - plain);
    assert(at(v, start)->y == at(v, 0)->y + 20);
    assert(at(v, start + 4)->y == at(v, start)->y + 20);
    sb_view_destroy(v);

    v = page(&m, "<style>html,body,p{margin:0;padding:0}"
                 "p{font-size:20px;overflow-wrap:break-word}</style><p>abc</p>", 3);
    assert(at(v, 0)->y < at(v, 1)->y && at(v, 1)->y < at(v, 2)->y);
    sb_view_destroy(v);

    /* One opted-out fragment keeps the entire joined word unbroken. */
    v = page(&m, "<style>html,body,p{margin:0;padding:0}"
                 "p{overflow-wrap:anywhere}span{overflow-wrap:normal}</style>"
                 "<p><span>abc</span>defghij</p>", 20);
    assert(at(v, 0)->y == at(v, 9)->y);
    sb_view_destroy(v);

    /* Full-run measurement succeeds before a later prefix probe fails. */
    const char *probe = "<style>html,body,p{margin:0;padding:0}"
                        "p{overflow-wrap:anywhere}</style><p>abcdefghij</p>";
    v = page(&m, probe, 100);
    old = v->layout.commands;
    used = v->used;
    assert(!sb_view_select(v, 2, 8));
    m.fail_prefix = 1;
    m.failed = 0;
    assert(sb_view_layout(v, 15) == -1 && m.failed);
    assert(v->layout.commands == old && v->layout.width == 100 && v->used == used);
    slice(v, "cdefgh");
    m.fail_prefix = 0;
    sb_view_destroy(v);

    const char *pre = "<style>html,body,pre{margin:0;padding:0}"
                      "pre{font-size:20px;overflow-wrap:anywhere}</style><pre>abcdef</pre>";
    v = page(&m, pre, 10);
    assert(at(v, 0) == at(v, 5));
    sb_view_destroy(v);
    /* Combining marks and emoji sequences may cross styled runs, but each
     * whole grapheme stays together while the word wraps. */
    const char *unicode = "<style>html,body,p{margin:0;padding:0}"
                          "p{font-size:20px;overflow-wrap:anywhere}</style>"
                          "<p><a id=unicode href='#x'>a<span>\xcc\x81</span>"
                          "b\xf0\x9f\x91\xa8<span>\xe2\x80\x8d\xf0\x9f\x91\xa9</span>"
                          "\xe2\x80\x8d\xf0\x9f\x91\xa7"
                          "\xf0\x9f\x87\xba<span>\xf0\x9f\x87\xb8</span>z</a></p>";
    v = page(&m, unicode, 10);
    plain = sb_view_text(v);
    const char *family = strstr(plain, "\xf0\x9f\x91\xa8");
    const char *flag = strstr(plain, "\xf0\x9f\x87\xba");
    assert(family && flag && !strncmp(plain, "a\xcc\x81", 3));
    size_t family_offset = (size_t)(family - plain), flag_offset = (size_t)(flag - plain);
    assert(at(v, 0)->y == at(v, 1)->y);
    assert(at(v, family_offset)->y == at(v, family_offset + 4)->y &&
           at(v, family_offset)->y == at(v, flag_offset - 1)->y);
    assert(at(v, flag_offset)->y == at(v, flag_offset + 4)->y);
    assert(at(v, 0)->y < at(v, flag_offset)->y);
    assert(sb_view_select(v, 1, 3) == -1 && sb_view_select(v, flag_offset, flag_offset + 4) == -1);
    assert(!sb_view_select(v, strlen(plain), 0));
    slice(v, plain);
    const sb_command *flag_run = at(v, flag_offset);
    assert(sb_view_link_at(v, flag_run->x + 1, flag_run->y + 1) == by_id(v, "unicode"));
    size_t caret = sb_view_caret_at(v, flag_run->x + 1, flag_run->y + 1);
    assert(caret == flag_offset || caret == flag_offset + 8);
    old = v->layout.commands;
    used = v->used;
    int (*saved_boundaries)(const char *, size_t, unsigned char *) = v->boundaries;
    v->boundaries = fail_boundaries;
    assert(sb_view_layout(v, 15) == -1);
    assert(v->layout.commands == old && v->layout.width == 10 && v->used == used);
    slice(v, plain);
    v->boundaries = saved_boundaries;
    sb_view_destroy(v);

    /* A grapheme wider than its box still makes forward progress intact. */
    const char *narrow = "<style>html,body,p{margin:0;padding:0}"
                         "p{width:0;font-size:20px;overflow-wrap:anywhere}</style>"
                         "<p>a\xcc\x81" "b</p>";
    v = page(&m, narrow, 100);
    assert(at(v, 0)->y == at(v, 1)->y && at(v, 3)->y > at(v, 0)->y);
    sb_view_destroy(v);
    v = page(&m, "<style>html,body,p{margin:0;padding:0}"
                 "p{overflow-wrap:anywhere}</style><p>a\xcc\x81" "b</p>", 1);
    assert(at(v, 0)->y == at(v, 1)->y && at(v, 3)->y > at(v, 0)->y);
    sb_view_destroy(v);

    size_t n = 4000;
    const char *prefix = "<style>html,body,p{margin:0;padding:0}"
                         "p{overflow-wrap:anywhere}</style><p>";
    const char *suffix = "</p>";
    size_t p = strlen(prefix), q = strlen(suffix);
    char *long_page = malloc(p + n + q + 1);
    assert(long_page);
    memcpy(long_page, prefix, p);
    memset(long_page + p, 'a', n);
    memcpy(long_page + p + n, suffix, q + 1);
    m.bytes = 0;
    v = page(&m, long_page, 25);
    assert(strlen(sb_view_text(v)) == n);
    assert(at(v, 0)->y < at(v, n - 1)->y);
    assert(m.bytes < n * 32); /* reject repeated whole-suffix measurement */
    assert(!sb_view_layout(v, 1000));
    assert(at(v, 0)->y < at(v, n - 1)->y);
    sb_view_destroy(v);
    free(long_page);

    /* Non-ASCII words must not repeatedly measure the whole remainder. */
    n = 2000;
    p = strlen(prefix);
    long_page = malloc(p + 2 * n + q + 1);
    assert(long_page);
    memcpy(long_page, prefix, p);
    for (size_t i = 0; i < n; ++i) {
        long_page[p + 2 * i] = (char)0xc3;
        long_page[p + 2 * i + 1] = (char)0xa9;
    }
    memcpy(long_page + p + 2 * n, suffix, q + 1);
    m.bytes = 0;
    v = page(&m, long_page, 25);
    assert(strlen(sb_view_text(v)) == 2 * n);
    assert(at(v, 0)->y < at(v, 2 * n - 1)->y);
    assert(m.bytes < 2 * n * 32);
    sb_view_destroy(v);
    free(long_page);
    puts("overflow wrap checks passed");
    return 0;
}
