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
static sb_metrics ahem(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * size, size, 0};
}
static const sb_command *command(const sb_view *v, size_t node, sb_op op) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == op)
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
/* The implicit-track fixtures supply their own sizing rules. Reuse the
 * original support stylesheet and a one-em advance for Ahem. Select the
 * fixed and intrinsic cases, excluding implicit minmax() for now. */
typedef enum { EXPLICIT, IMPLICIT, AUTO_FLOW } fixture;
static int run(const char *root, const char *path, fixture kind) {
    bool implicit = kind != EXPLICIT, flow = kind == AUTO_FLOW;
    char html[16384], css[8192], adapted[32768];
    size_t length = read_file(root, path, html, sizeof html);
    size_t css_length = read_file(root, "css/support/grid.css", css, sizeof css);
    const char *link = implicit ? "<link rel=\"stylesheet\" href=\"/css/support/grid.css\">" :
                        "<link href=\"/css/support/grid.css\" rel=\"stylesheet\"/>";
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
    if (implicit) {
        /* The engine accepts longhands for grid.css's font:10px/1 Ahem. */
        const char metrics[] = "<style>.sizedToGridArea{font-size:10px;line-height:10px}</style>";
        assert(adapted_length + sizeof metrics <= sizeof adapted);
        memcpy(adapted + adapted_length, metrics, sizeof metrics - 1);
        adapted_length += sizeof metrics - 1;
    }
    adapted[adapted_length] = 0;
    sb_view *v = sb_view_create(implicit ? ahem : measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, adapted, adapted_length));
    int errors = 0;
    for (int scale = 1; scale <= 2; ++scale) {
        assert(!sb_view_set_zoom(v, scale * 100) && !sb_view_layout(v, 800 * scale));
        size_t grids = 0, items = 0;
        for (size_t i = 0; i < v->doc.count; ++i) {
            const sb_node *grid = &v->doc.nodes[i];
            if (!grid->tag || strcmp(grid->tag, "div")) continue;
            if (implicit) {
                if (!strstr(grid->classes, "grid gridAutoMinMaxContent") &&
                    !strstr(grid->classes, "grid gridAutoFixedFixed")) continue;
            } else if (!selected(grid->classes)) continue;
            ++grids;
            sb_op op = implicit ? SB_FILL : SB_PUSH_CLIP;
            const sb_command *parent = command(v, i, op);
            assert(parent);
            size_t count = 0;
            for (size_t j = grid->first; j; j = v->doc.nodes[j].next) {
                const sb_node *node = &v->doc.nodes[j];
                if (!node->tag) continue;
                assert(!strcmp(node->tag, "div"));
                if (implicit) assert(strstr(node->classes, "sizedToGridArea"));
                else assert(!strcmp(node->classes, "autoRowAutoColumn"));
                int x = expected(node, "data-offset-x"), y = expected(node, "data-offset-y");
                int w = expected(node, "data-expected-width"), h = expected(node, "data-expected-height");
                const sb_command *box = command(v, j, op);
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
            if (implicit) expected_count = flow ? 2 : 1;
            assert(count == expected_count);
        }
        if (!implicit) assert(grids == 5 && items == 10);
        else if (flow) assert(grids == 8 && items == 16);
        else assert(grids == 2 && items == 2);
    }
    sb_view_destroy(v);
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    int errors = run(argv[1], "css/css-grid/grid-definition/explicit-grid-size-001.html", EXPLICIT);
    errors += run(argv[1], "css/css-grid/implicit-grids/grid-auto-columns-rows-resolution-001.html", IMPLICIT);
    errors += run(argv[1], "css/css-grid/implicit-grids/grid-auto-columns-rows-auto-flow-resolution-001.html", AUTO_FLOW);
    if (errors) fprintf(stderr, "%d WPT implicit-grid geometry mismatches\n", errors);
    else puts("WPT implicit-grid subset: 15 grids, 28 items at 100% and 200%");
    return errors ? 1 : 0;
}
