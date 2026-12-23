#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* WPT's unchanged testharness inputs are read offline; scripts do not run. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static size_t fixture(const char *directory, const char *name, char *html, size_t capacity) {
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
static size_t id(const sb_view *v, const char *name) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].id, name)) return i;
    assert(!"missing WPT element");
    return 0;
}
static int specificity(const char *directory) {
    char html[16384];
    size_t length = fixture(directory, "is-specificity.html", html, sizeof html);
    sb_view *v = load(html, length);
    const sb_style *target = &v->doc.nodes[id(v, "target")].style;
    int errors = target->font_size != 10 || target->width != 30 || target->height != 20;
    if (errors) fprintf(stderr, "is-specificity: expected font 10 width 30 height 20; got %d %d %d\n",
                        target->font_size, target->width, target->height);
    sb_view_destroy(v);

    length = fixture(directory, "is-nested.html", html, sizeof html);
    v = load(html, length);
    const sb_style *d = &v->doc.nodes[id(v, "d1")].style;
    const sb_style *e = &v->doc.nodes[id(v, "e1")].style;
    if (d->color != 0xffff00 || d->font_size != 20 || d->width != 10 || e->color != 0xff0000) {
        fprintf(stderr, "is-nested: expected yellow/20/10 and red; got %06x/%d/%d and %06x\n",
                d->color, d->font_size, d->width, e->color);
        ++errors;
    }
    sb_view_destroy(v);

    length = fixture(directory, "selector-specificity.html", html, sizeof html);
    v = load(html, length);
    size_t node = id(v, "div");
    const char *classes[] = {"foo", "foo bar", "qux", "foo bar qux", "foo bar baz qux"};
    const int expected[] = {32, 12, 24, 12, 36};
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; ++i) {
        assert(!sb_document_update(v, node, classes[i], NULL));
        int actual = v->doc.nodes[node].style.font_size;
        if (actual != expected[i]) {
            fprintf(stderr, "selector-specificity %s: expected %d, got %d\n", classes[i], expected[i], actual);
            ++errors;
        }
    }
    /* The fixture's italic/oblique assertions require unsupported font-style. */
    sb_view_destroy(v);
    return errors;
}

/* Derive each selector and expected IDs from WPT's original test_selector
 * calls. A temporary appended stylesheet turns selection into a paint-independent
 * computed color check on the original DOM. Scripts remain inert. */
static int queries(const char *directory, const char *name, int expected_cases, int expected_skips) {
    char html[32768], augmented[35000];
    size_t length = fixture(directory, name, html, sizeof html);
    const char *cursor = html;
    int cases = 0, skipped = 0, errors = 0;
    while ((cursor = strstr(cursor, "test_selector('")) != NULL) {
        cursor += strlen("test_selector('");
        const char *end = strchr(cursor, '\'');
        assert(end && end > cursor && (size_t)(end - cursor) < 1024);
        char selector[1024];
        memcpy(selector, cursor, (size_t)(end - cursor)); selector[end - cursor] = 0;
        const char *list = strchr(end, '['), *close = list ? strchr(list, ']') : NULL;
        assert(close && close > list);
        unsigned expected = 0;
        for (const char *q = list + 1; q < close; ++q) {
            if (*q >= 'a' && *q <= 'f') expected |= 1u << (*q - 'a');
            else assert(*q == ' ' || *q == ',');
        }
        cursor = close + 1;
        /* Hover depends on interactive state, which this adapter does not set. */
        if (strstr(selector, ":hover")) { ++skipped; continue; }
        int n = snprintf(augmented, sizeof augmented, "%s<style>div{color:red}%s{color:green!important}</style>",
                         html, selector);
        assert(n > 0 && (size_t)n < sizeof augmented && (size_t)n > length);
        sb_view *v = load(augmented, (size_t)n);
        for (int i = 0; i < 6; ++i) {
            char label[] = {(char)('a' + i), 0};
            uint32_t color = v->doc.nodes[id(v, label)].style.color;
            uint32_t wanted = expected & (1u << i) ? 0x008000 : 0xff0000;
            if (color != wanted) {
                fprintf(stderr, "%s: selector %s element %s expected %06x got %06x\n",
                        name, selector, label, wanted, color);
                ++errors;
            }
        }
        sb_view_destroy(v);
        ++cases;
    }
    assert(cases == expected_cases && skipped == expected_skips);
    printf("%s: %d supported assertions, %d skipped, %d mismatches\n", name, cases, skipped, errors);
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    int errors = specificity(argv[1]);
    errors += queries(argv[1], "is-where-basic.html", 15, 0);
    errors += queries(argv[1], "is-where-not.html", 18, 0);
    errors += queries(argv[1], "not-complex.html", 19, 1);
    if (errors) fprintf(stderr, "%d WPT logical selector mismatches\n", errors);
    else puts("WPT logical selector checks passed");
    return errors ? 1 : 0;
}
