#include "core/internal.h"
#include "core/utf8.h"
#include "html/entities.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    (void)size;
    return (sb_metrics){(int)strlen(text) * 4, 12, 4};
}
static size_t tag(const sb_document *doc, const char *name) {
    for (size_t i = 0; i < doc->count; ++i)
        if (doc->nodes[i].tag && !strcmp(doc->nodes[i].tag, name)) return i;
    assert(!"missing tag");
    return 0;
}
static void exhaustive(sb_view *v) {
    const size_t count = sizeof(sb_entities) / sizeof(sb_entities[0]);
    assert(count == 2125);
    char *html = malloc(262144), *expected = malloc(262144);
    assert(html && expected);
    size_t h = 0, e = 0;
    memcpy(html + h, "<p>", 3);
    h += 3;
    for (size_t i = 0; i < count; ++i) {
        const size_t n = strlen(sb_entities[i].name);
        assert(n && h + n + 3 < 262144 && e + 9 < 262144);
        if (i) assert(strcmp(sb_entities[i - 1].name, sb_entities[i].name) < 0);
        html[h++] = '&';
        memcpy(html + h, sb_entities[i].name, n);
        h += n;
        html[h++] = ';';
        html[h++] = '|';
        e += sb_encode_utf8(expected + e, sb_entities[i].first);
        if (sb_entities[i].second) e += sb_encode_utf8(expected + e, sb_entities[i].second);
        expected[e++] = '|';
    }
    memcpy(html + h, "</p>", 4);
    h += 4;
    expected[e] = 0;
    sb_document doc = {0};
    doc.arena.view = v;
    assert(!sb_parse(&doc, (const unsigned char *)html, h));
    size_t p = tag(&doc, "p"), child = doc.nodes[p].first;
    assert(child && !doc.nodes[child].tag && !doc.nodes[child].next);
    assert(strlen(doc.nodes[child].text) == e && !memcmp(doc.nodes[child].text, expected, e));
    sb_release(&doc.arena);
    free(expected);
    free(html);
}
static void legacy_and_expansion(sb_view *v) {
    char input[8192], expected[8192];
    size_t used = 0, length = 0;
    memcpy(input, "<p>", 3);
    used = 3;
    for (size_t i = 0; i < sizeof(sb_entities) / sizeof(sb_entities[0]); ++i) {
        if (!sb_entities[i].legacy) continue;
        size_t n = strlen(sb_entities[i].name);
        assert(used + n + 2 < sizeof(input) && length + 9 < sizeof(expected));
        input[used++] = '&';
        memcpy(input + used, sb_entities[i].name, n);
        used += n;
        input[used++] = '!';
        length += sb_encode_utf8(expected + length, sb_entities[i].first);
        if (sb_entities[i].second)
            length += sb_encode_utf8(expected + length, sb_entities[i].second);
        expected[length++] = '!';
    }
    memcpy(input + used, "</p>", 4);
    used += 4;
    sb_document doc = {0};
    doc.arena.view = v;
    assert(!sb_parse(&doc, (const unsigned char *)input, used));
    size_t child = doc.nodes[tag(&doc, "p")].first;
    assert(child && strlen(doc.nodes[child].text) == length &&
           !memcmp(doc.nodes[child].text, expected, length));
    sb_release(&doc.arena);

    used = length = 0;
    for (size_t i = 0; i < 1000; ++i) {
        memcpy(input + used, "&nLt;", 5);
        used += 5;
        length += sb_encode_utf8(expected + length, 0x226a);
        length += sb_encode_utf8(expected + length, 0x20d2);
    }
    doc = (sb_document){0};
    doc.arena.view = v;
    assert(!sb_parse(&doc, (const unsigned char *)input, used));
    child = doc.nodes[tag(&doc, "body")].first;
    assert(child && strlen(doc.nodes[child].text) == length &&
           !memcmp(doc.nodes[child].text, expected, length));
    sb_release(&doc.arena);
}
static void contexts(sb_view *v) {
    const char *html = "<title>&copy; &nLt;</title><p>"
        "&notin; &notit; &amp=1 &zzZZ; &AMP; &aMp; "
        "&nLt;&nLt;&nGt;&nGt;</p>"
        "<a id='&notit;' href='?x=&amp=1' title='&copy; &nGt;'>link</a>"
        "<img alt='&copy; &notit;'>";
    sb_document doc = {0};
    doc.arena.view = v;
    assert(!sb_parse(&doc, (const unsigned char *)html, strlen(html)));
    assert(!strcmp(doc.title, "© ≪⃒"));
    size_t p = tag(&doc, "p"), child = doc.nodes[p].first;
    assert(!strcmp(doc.nodes[child].text,
        "∉ ¬it; &=1 &zzZZ; & &aMp; ≪⃒≪⃒≫⃒≫⃒"));
    size_t a = tag(&doc, "a"), img = tag(&doc, "img");
    assert(!strcmp(doc.nodes[a].id, "&notit;") && !strcmp(doc.nodes[a].href, "?x=&amp=1"));
    assert(!strcmp(doc.nodes[img].alt, "© &notit;"));
    sb_release(&doc.arena);
}
static void numeric(sb_view *v) {
    static const uint32_t c1[] = {
        0x20ac, 0x81, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
        0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8d, 0x017d, 0x8f,
        0x90, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
        0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x9d, 0x017e, 0x0178
    };
    char input[2048], expected[2048];
    size_t used = 0, length = 0;
    memcpy(input, "<p>", 3);
    used = 3;
    for (size_t i = 0; i < sizeof(c1) / sizeof(c1[0]); ++i) {
        int n = snprintf(input + used, sizeof(input) - used, "&#%zu;|", i + 128);
        assert(n > 0 && (size_t)n < sizeof(input) - used);
        used += (size_t)n;
        length += sb_encode_utf8(expected + length, c1[i]);
        expected[length++] = '|';
    }
    memcpy(input + used, "</p>", 4);
    used += 4;
    sb_document doc = {0};
    doc.arena.view = v;
    assert(!sb_parse(&doc, (const unsigned char *)input, used));
    size_t child = doc.nodes[tag(&doc, "p")].first;
    assert(child && strlen(doc.nodes[child].text) == length &&
           !memcmp(doc.nodes[child].text, expected, length));
    sb_release(&doc.arena);

    const char *html = "<style>&#65;</style><p id='&#65z &#x41g' title='&#x; '>"
        "&#65z &#x41g &#000065z &#x000041g &#; &#x; &#xQ &#0; &#xD800; &#1114112; "
        "&#9999999999999999999999999999999999999999; &#xFDD0; &#x10FFFF;</p>";
    doc = (sb_document){0};
    doc.arena.view = v;
    assert(!sb_parse(&doc, (const unsigned char *)html, strlen(html)));
    size_t p = tag(&doc, "p"), style = tag(&doc, "style");
    assert(!strcmp(doc.nodes[p].id, "Az Ag"));
    assert(!strcmp(doc.nodes[doc.nodes[style].first].text, "&#65;"));
    assert(!strcmp(doc.nodes[doc.nodes[p].first].text,
        "Az Ag Az Ag &#; &#x; &#xQ � � � � ﷐ \xf4\x8f\xbf\xbf"));
    sb_release(&doc.arena);

    const char *pre = "<pre>&#10X</pre>";
    assert(!sb_view_load_html(v, pre, strlen(pre)) && !sb_view_layout(v, 80));
    assert(!strcmp(sb_view_text(v), "X"));
}
static void wrapping(sb_view *v) {
    const char *html = "<p>A&nbsp;B C</p><pre>X&NewLine;Y</pre>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 16));
    const char *plain = sb_view_text(v);
    assert(!strcmp(plain, "A\xc2\xa0" "B C\nX\nY"));
    int first = sb_view_text_y(v, 0), b = sb_view_text_y(v, 3), c = sb_view_text_y(v, 5);
    assert(first >= 0 && first == b && c > first);
    assert(!sb_view_find(v, "A B", 0) && sb_view_find(v, "A\xc2\xa0" "B", 0));
    size_t length;
    const char *selected = sb_view_selection(v, &length);
    assert(selected && length == 4 && !memcmp(selected, "A\xc2\xa0" "B", 4));
    assert(sb_view_text_y(v, 9) > sb_view_text_y(v, 7));
    const char *leading = "<pre>&NewLine;X</pre>";
    assert(!sb_view_load_html(v, leading, strlen(leading)) && !sb_view_layout(v, 80));
    assert(!strcmp(sb_view_text(v), "X")); /* pre drops its first newline */
}
int main(void) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v);
    contexts(v);
    exhaustive(v);
    legacy_and_expansion(v);
    numeric(v);
    wrapping(v);
    sb_view_destroy(v);
    puts("Named entity tests passed");
    return 0;
}
