#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Adapt every original item annotation in these three fixtures, plus the two
 * original container-width annotations. The width arrays for the negative
 * and trailing fixtures are independently derived from their track sizes and
 * gaps; they are not WPT annotations. WPT JavaScript is not executed. */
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
static int check(const char *directory, const char *name, const size_t *expected_counts,
                 size_t expected_grids, size_t expected_items, const int *derived_widths,
                 size_t annotated_widths) {
    char path[2048], html[8192];
    int n = snprintf(path, sizeof path, "%s/css/css-grid/placement/%s", directory, name);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(html, 1, sizeof html - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    html[length] = 0;
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length));
    int errors = 0;
    for (int scale = 1; scale <= 2; ++scale) {
        assert(!sb_view_set_zoom(v, scale * 100) && !sb_view_layout(v, 800 * scale));
        size_t grids = 0, items = 0, widths = 0;
        for (size_t i = 0; i < v->doc.count; ++i) {
            const sb_node *grid = &v->doc.nodes[i];
            if (!grid->tag || strcmp(grid->tag, "div") || strncmp(grid->classes, "grid ", 5)) continue;
            assert(grids < expected_grids);
            const sb_command *parent = clip(v, i);
            assert(parent);
            if (derived_widths || strstr(grid->classes, " maxContent")) {
                int w = derived_widths ? derived_widths[grids] : expected(grid, "data-expected-width");
                if (parent->w != w * scale) {
                    fprintf(stderr, "%s grid %zu at %d%%: %s width expected %d got %d\n",
                            name, grids + 1, scale * 100, derived_widths ? "derived" : "annotated",
                            w * scale, parent->w);
                    ++errors;
                }
                if (!derived_widths) ++widths;
            }
            size_t count = 0;
            for (size_t j = grid->first; j; j = v->doc.nodes[j].next) {
                const sb_node *node = &v->doc.nodes[j];
                if (!node->tag) continue;
                assert(!strcmp(node->tag, "div"));
                int x = expected(node, "data-offset-x"), y = expected(node, "data-offset-y");
                int w = expected(node, "data-expected-width"), h = expected(node, "data-expected-height");
                const sb_command *box = clip(v, j);
                if (!box || box->w != w * scale || box->h != h * scale ||
                    box->x != parent->x + x * scale || box->y != parent->y + y * scale) {
                    fprintf(stderr, "%s grid %zu item %zu at %d%%: expected offset %d,%d size %dx%d, got %d,%d %dx%d\n",
                            name, grids + 1, count, scale * 100, x * scale, y * scale, w * scale, h * scale,
                            box ? box->x - parent->x : -9999, box ? box->y - parent->y : -9999,
                            box ? box->w : -1, box ? box->h : -1);
                    ++errors;
                }
                ++count;
                ++items;
            }
            assert(count == expected_counts[grids]);
            ++grids;
        }
        assert(grids == expected_grids && items == expected_items && widths == annotated_widths);
    }
    sb_view_destroy(v);
    printf("%s: %zu grids, %zu items, %zu %s container widths at 100%% and 200%%\n",
           name, expected_grids, expected_items, derived_widths ? expected_grids : annotated_widths,
           derived_widths ? "derived" : "annotated");
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    const size_t negative[] = {3, 2, 2, 3, 3, 2, 3};
    const size_t locked[] = {4, 5, 4, 6, 8, 4, 4, 5};
    const size_t trailing[] = {2, 3, 2, 2, 3, 2, 3, 2};
    const int negative_widths[] = {150, 150, 150, 180, 90, 150, 150};
    const int trailing_widths[] = {130, 90, 50, 50, 150, 50, 110, 620};
    int errors = check(argv[1], "grid-negative-line-placement-001.html", negative, 7, 18,
                       negative_widths, 0);
    errors += check(argv[1], "grid-implicit-columns-for-items-locked-to-row-001.html", locked, 8, 40,
                    NULL, 2);
    errors += check(argv[1], "grid-implicit-track-placement-001.html", trailing, 8, 19,
                    trailing_widths, 0);
    if (errors) fprintf(stderr, "%d WPT grid placement mismatches\n", errors);
    return errors ? 1 : 0;
}
