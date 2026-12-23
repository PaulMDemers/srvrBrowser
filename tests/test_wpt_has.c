#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Run pinned WPT inputs without executing their testharness scripts. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static size_t read_fixture(const char *directory, const char *name, char *html, size_t capacity) {
    char path[2048];
    int n = snprintf(path, sizeof path, "%s/%s", directory, name);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(html, 1, capacity - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    html[length] = 0;
    return length;
}
static sb_view *load(const char *html, size_t length) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length) && !sb_view_layout(v, 800));
    return v;
}
static size_t by_id(const sb_view *v, const char *name) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].id, name)) return i;
    assert(!"missing WPT element");
    return 0;
}
/* Turn each original WPT querySelectorAll assertion into a temporary style
 * rule, and compare all original candidate IDs with the annotated result. */
static int queries(const char *directory, const char *name, int total, int numbered, int count_expected) {
    char html[16384], augmented[18000];
    size_t length = read_fixture(directory, name, html, sizeof html);
    const char *cursor = html;
    int cases = 0, errors = 0;
    while ((cursor = strstr(cursor, "test_selector_all('")) != NULL) {
        cursor += strlen("test_selector_all('");
        const char *end = strchr(cursor, '\'');
        assert(end && end > cursor && end - cursor < 1024);
        char selector[1024];
        memcpy(selector, cursor, (size_t)(end - cursor)); selector[end - cursor] = 0;
        const char *list = strchr(end, '['), *close = list ? strchr(list, ']') : NULL;
        assert(close && close > list);
        unsigned char expected[81] = {0};
        const char *q = list + 1;
        while (q < close) {
            if (*q == ' ' || *q == ',') { ++q; continue; }
            int i;
            if (numbered) {
                assert(q + 3 <= close && *q == 'd' && q[1] >= '0' && q[1] <= '9' && q[2] >= '0' && q[2] <= '9');
                i = (q[1] - '0') * 10 + q[2] - '0'; q += 3;
            } else { assert(*q >= 'a' && *q <= 'k'); i = *q++ - 'a' + 1; }
            assert(i > 0 && i <= total); expected[i] = 1;
        }
        cursor = close + 1;
        int n = snprintf(augmented, sizeof augmented, "%s<style>div{color:red}%s{color:green!important}</style>", html, selector);
        assert(n > 0 && (size_t)n < sizeof augmented && (size_t)n > length);
        sb_view *v = load(augmented, (size_t)n);
        for (int i = 1; i <= total; ++i) {
            char label[8];
            if (numbered) snprintf(label, sizeof label, "d%02d", i);
            else snprintf(label, sizeof label, "%c", 'a' + i - 1);
            uint32_t actual = v->doc.nodes[by_id(v, label)].style.color;
            uint32_t wanted = expected[i] ? 0x008000 : 0xff0000;
            if (actual != wanted) {
                fprintf(stderr, "%s: %s / %s expected %06x got %06x\n", name, selector, label, wanted, actual);
                ++errors;
            }
        }
        sb_view_destroy(v);
        ++cases;
    }
    assert(cases == count_expected);
    printf("%s: %d original query assertions, %d mismatches\n", name, cases, errors);
    return errors;
}
/* Translate only WPT's custom-property PASS/FAIL declarations to colors,
 * preserving selectors and order; custom properties are not implemented. */
static int specificity(const char *directory) {
    char html[8192], augmented[12000];
    size_t length = read_fixture(directory, "has-specificity.html", html, sizeof html);
    int errors = 0;
    for (int test = 0; test < 8; ++test) {
        int n = snprintf(augmented, sizeof augmented, "%s<style>div{background:blue}", html);
        assert(n > 0 && (size_t)n > length && (size_t)n < sizeof augmented);
        const char *p = html;
        int rules = 0;
        while ((p = strstr(p, "--t")) != NULL) {
            int index; char value[8];
            if (sscanf(p, "--t%d:%7[^;]", &index, value) == 2 && index == test) {
                const char *start = p;
                while (start > html && start[-1] != '\n') --start;
                const char *brace = memchr(start, '{', (size_t)(p - start));
                assert(brace && (!strcmp(value, "PASS") || !strcmp(value, "FAIL")));
                int added = snprintf(augmented + n, sizeof augmented - (size_t)n, "%.*s{background:%s}",
                                     (int)(brace - start), start, !strcmp(value, "PASS") ? "green" : "red");
                assert(added > 0 && (size_t)added < sizeof augmented - (size_t)n);
                n += added; ++rules;
            }
            ++p;
        }
        assert(rules == 2);
        assert((size_t)n + strlen("</style>") < sizeof augmented);
        strcpy(augmented + n, "</style>"); n += (int)strlen("</style>");
        sb_view *v = load(augmented, (size_t)n);
        const sb_style *style = &v->doc.nodes[by_id(v, "div")].style;
        if (!style->has_background || style->background != 0x008000) {
            fprintf(stderr, "has-specificity --t%d did not select PASS\n", test); ++errors;
        }
        sb_view_destroy(v);
    }
    return errors;
}
static void color_is(const sb_view *v, const char *id, uint32_t color) {
    assert(v->doc.nodes[by_id(v, id)].style.color == color);
}
static int style_and_mutation(const char *directory) {
    char html[16384];
    size_t length = read_fixture(directory, "has-where-computed.html", html, sizeof html);
    sb_view *v = load(html, length);
    int found = 0;
    for (size_t i = 0; i < v->doc.count; ++i) if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].classes, "baz")) {
        assert(v->doc.nodes[i].style.has_background && v->doc.nodes[i].style.background == 0xe2e8f0); ++found;
    }
    assert(found == 1); sb_view_destroy(v);
    length = read_fixture(directory, "has-style-sharing-001.html", html, sizeof html);
    v = load(html, length); found = 0;
    for (size_t i = 0; i < v->doc.count; ++i) if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].tag, "div")) {
        assert(v->doc.nodes[i].style.background == (found ? 0x0000ff : 0x008000)); ++found;
    }
    assert(found == 2); sb_view_destroy(v);
    length = read_fixture(directory, "invalidation/has-with-not.html", html, sizeof html);
    v = load(html, length); size_t child = by_id(v, "subject_child"), descendant = by_id(v, "subject_descendant");
    color_is(v, "subject", 0x808080);
    assert(!sb_document_update(v, child, "", NULL)); color_is(v, "subject", 0x008000);
    assert(!sb_document_update(v, child, "test", NULL)); color_is(v, "subject", 0x808080);
    assert(!sb_document_update(v, descendant, "", NULL)); color_is(v, "subject", 0xff0000);
    assert(!sb_document_update(v, descendant, "test", NULL)); color_is(v, "subject", 0x808080);
    sb_view_destroy(v);
    length = read_fixture(directory, "invalidation/has-shared-argument-multiple-rules.html", html, sizeof html);
    v = load(html, length); size_t container = by_id(v, "container");
    color_is(v, "a", 0x808080); color_is(v, "b", 0x808080);
    assert(!sb_document_update(v, container, "x", NULL)); color_is(v, "a", 0x008000); color_is(v, "b", 0x008000);
    assert(!sb_document_update(v, container, "", NULL)); color_is(v, "a", 0x808080); color_is(v, "b", 0x808080);
    sb_view_destroy(v);
    return 0;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    int errors = queries(argv[1], "has-basic.html", 11, 0, 15);
    errors += queries(argv[1], "has-relative-argument.html", 80, 1, 35);
    errors += specificity(argv[1]);
    errors += style_and_mutation(argv[1]);
    if (errors) fprintf(stderr, "%d WPT :has mismatches\n", errors);
    else puts("WPT :has checks passed");
    return errors ? 1 : 0;
}
