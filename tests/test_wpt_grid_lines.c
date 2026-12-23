#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Adapt all original check-layout annotations; no WPT JavaScript executes. */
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
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    char path[2048], html[8192];
    int n = snprintf(path, sizeof path, "%s/css/css-grid/implicit-grids/"
                     "grid-item-placed-in-trailing-implicit-column-001.html", argv[1]);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(html, 1, sizeof html - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    html[length] = 0;
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length));
    const char *ids[] = {"explicit-end", "auto-end", "cycling", "with-gap"};
    const size_t expected_counts[] = {2, 1, 3, 1};
    int errors = 0;
    for (int scale = 1; scale <= 2; ++scale) {
        assert(!sb_view_set_zoom(v, scale * 100) && !sb_view_layout(v, 800 * scale));
        size_t grids = 0, items = 0;
        for (size_t i = 0; i < v->doc.count; ++i) {
            const sb_node *grid = &v->doc.nodes[i];
            if (!grid->tag || strcmp(grid->tag, "div") || strcmp(grid->classes, "grid")) continue;
            assert(grids < 4 && !strcmp(grid->id, ids[grids]));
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
                    fprintf(stderr, "%s item %zu at %d%%: expected offset %d,%d size %dx%d, got %d,%d %dx%d\n",
                            ids[grids], count, scale * 100, x * scale, y * scale, w * scale, h * scale,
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
        assert(grids == 4 && items == 7);
    }
    sb_view_destroy(v);
    if (errors) fprintf(stderr, "%d WPT grid line placement mismatches\n", errors);
    else puts("WPT grid lines: 4 grids, 7 annotated items at 100% and 200%");
    return errors ? 1 : 0;
}
