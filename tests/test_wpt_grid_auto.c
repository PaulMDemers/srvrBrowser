#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Static adaptation of the five no-grid-template-areas cases in the pinned
 * explicit-grid-size fixture. The other six grids use named areas and are
 * excluded, including those that combine areas and explicit tracks. The first
 * selected case also requires grid-auto-columns:10px. Original CSS is
 * embedded at its link; WPT's JavaScript harness is not executed. */
static size_t read_file(const char *root, const char *path, char *out, size_t capacity) {
    char filename[2048];
    int n = snprintf(filename, sizeof filename, "%s/%s", root, path);
    assert(n > 0 && (size_t)n < sizeof filename);
    FILE *f = fopen(filename, "rb");
    assert(f);
    size_t length = fread(out, 1, capacity - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    out[length] = 0;
    return length;
}
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static const sb_command *clip(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_PUSH_CLIP)
            return &v->layout.commands[i];
    return NULL;
}
static int expected(const sb_node *node, const char *name) {
    for (const sb_attr *a = node->attributes; a; a = a->next) {
        if (!strcmp(a->name, name)) {
            char *end;
            long value = strtol(a->value, &end, 10);
            assert(*a->value && !*end && value >= 0 && value <= 10000);
            return (int)value;
        }
    }
    assert(!"missing WPT geometry annotation");
    return 0;
}
static int selected(const char *classes) {
    return !strcmp(classes, "grid") || !strcmp(classes, "grid oneColumnOneRow") ||
           !strcmp(classes, "grid oneColumnTwoRows") || !strcmp(classes, "grid twoColumnsOneRow") ||
           !strcmp(classes, "grid twoColumnsTwoRows");
}
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    char html[16384], css[8192], adapted[32768];
    size_t length = read_file(argv[1], "css/css-grid/grid-definition/explicit-grid-size-001.html", html, sizeof html);
    size_t css_length = read_file(argv[1], "css/support/grid.css", css, sizeof css);
    const char *link = "<link href=\"/css/support/grid.css\" rel=\"stylesheet\"/>";
    const char *where = strstr(html, link);
    assert(where && !strstr(where + strlen(link), link));
    size_t prefix = (size_t)(where - html), suffix = length - prefix - strlen(link);
    assert(prefix + 7 + css_length + 8 + suffix < sizeof adapted);
    memcpy(adapted, html, prefix);
    memcpy(adapted + prefix, "<style>", 7);
    memcpy(adapted + prefix + 7, css, css_length);
    memcpy(adapted + prefix + 7 + css_length, "</style>", 8);
    memcpy(adapted + prefix + 7 + css_length + 8, where + strlen(link), suffix);
    size_t adapted_length = prefix + 7 + css_length + 8 + suffix;
    adapted[adapted_length] = 0;
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, adapted, adapted_length));
    int errors = 0;
    for (int scale = 1; scale <= 2; ++scale) {
        assert(!sb_view_set_zoom(v, scale * 100) && !sb_view_layout(v, 800 * scale));
        size_t grids = 0, items = 0;
        for (size_t i = 0; i < v->doc.count; ++i) {
            const sb_node *grid = &v->doc.nodes[i];
            if (!grid->tag || strcmp(grid->tag, "div") || !selected(grid->classes)) continue;
            ++grids;
            const sb_command *parent = clip(v, i);
            assert(parent);
            size_t count = 0;
            for (size_t j = grid->first; j; j = v->doc.nodes[j].next) {
                const sb_node *node = &v->doc.nodes[j];
                if (!node->tag) continue;
                assert(!strcmp(node->tag, "div") && !strcmp(node->classes, "autoRowAutoColumn"));
                int x = expected(node, "data-offset-x"), y = expected(node, "data-offset-y");
                int w = expected(node, "data-expected-width"), h = expected(node, "data-expected-height");
                const sb_command *box = clip(v, j);
                if (!box || box->w != w * scale || box->h != h * scale ||
                    box->x != parent->x + x * scale || box->y != parent->y + y * scale) {
                    fprintf(stderr, "%s item %zu at %d%%: expected offset %d,%d size %dx%d, got %d,%d %dx%d\n",
                            grid->classes, count, scale * 100, x * scale, y * scale, w * scale, h * scale,
                            box ? box->x - parent->x : -9999, box ? box->y - parent->y : -9999,
                            box ? box->w : -1, box ? box->h : -1);
                    ++errors;
                }
                ++count;
                ++items;
            }
            size_t expected_count = !strcmp(grid->classes, "grid twoColumnsTwoRows") ? 4u :
                (!strcmp(grid->classes, "grid oneColumnTwoRows") ||
                 !strcmp(grid->classes, "grid twoColumnsOneRow")) ? 2u : 1u;
            assert(count == expected_count);
        }
        assert(grids == 5 && items == 10);
    }
    sb_view_destroy(v);
    if (errors) fprintf(stderr, "%d WPT implicit-grid geometry mismatches\n", errors);
    else puts("WPT implicit-grid subset: 5 grids, 10 items at 100% and 200%");
    return errors ? 1 : 0;
}
