#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Adapt all item annotations from the two original fixtures. Their
 * max-content container width annotations are not checked. WPT JavaScript
 * is not executed. */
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
                 size_t expected_grids, size_t expected_items) {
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
        size_t grids = 0, items = 0;
        for (size_t i = 0; i < v->doc.count; ++i) {
            const sb_node *grid = &v->doc.nodes[i];
            if (!grid->tag || strcmp(grid->tag, "div") || strncmp(grid->classes, "grid ", 5)) continue;
            assert(grids < expected_grids);
            const sb_command *parent = clip(v, i);
            assert(parent);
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
        assert(grids == expected_grids && items == expected_items);
    }
    sb_view_destroy(v);
    printf("%s: %zu grids, %zu items at 100%% and 200%%; max-content container widths not checked\n",
           name, expected_grids, expected_items);
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    const size_t negative[] = {3, 2, 2, 3, 3, 2, 3};
    const size_t locked[] = {4, 5, 4, 6, 8, 4, 4, 5};
    int errors = check(argv[1], "grid-negative-line-placement-001.html", negative, 7, 18);
    errors += check(argv[1], "grid-implicit-columns-for-items-locked-to-row-001.html", locked, 8, 40);
    if (errors) fprintf(stderr, "%d WPT grid placement mismatches\n", errors);
    return errors ? 1 : 0;
}
