#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Static subset of flex-content-resolution-columns-001: 14 text-free
 * grids with fixed minmax minima and fr maxima, including overflow
 * and minimum clamps. Explicit placement declarations match auto order; this
 * adapter checks geometry, not the placement declarations. Text/Ahem,
 * and intrinsic sizing cases are outside this subset. The WPT
 * harness is not executed. The exact pinned grid.css replaces its link. */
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
    return !strcmp(classes, "grid gridMaxFlexContent") ||
           !strcmp(classes, "grid gridTwoMaxFlexContent") ||
           !strcmp(classes, "grid gridTwoDoubleMaxFlexContent") ||
           !strcmp(classes, "grid gridIgnoreSecondGridItem") ||
           !strcmp(classes, "grid gridRespectBaseSize") ||
           !strcmp(classes, "grid gridRespectProportions") ||
           !strcmp(classes, "grid gridRespectBaseSizeProportions") ||
           !strcmp(classes, "grid gridRespectBaseSizeBeforeProportions");
}
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    char html[16384], css[16384], adapted[32768];
    size_t length = read_file(argv[1], "css/css-grid/grid-definition/"
                              "flex-content-resolution-columns-001.html", html, sizeof html);
    size_t css_length = read_file(argv[1], "css/support/grid.css", css, sizeof css);
    const char *link = "<link rel=\"stylesheet\" href=\"/css/support/grid.css\">";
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
            int offset = 0;
            size_t count = 0;
            for (size_t j = grid->first; j; j = v->doc.nodes[j].next) {
                const sb_node *node = &v->doc.nodes[j];
                if (!node->tag) continue;
                assert(!strcmp(node->tag, "div"));
                int w = expected(node, "data-expected-width");
                int h = expected(node, "data-expected-height");
                const sb_command *box = clip(v, j);
                if (!box || box->w != w * scale || box->h != h * scale ||
                    box->x != parent->x + offset * scale || box->y != parent->y) {
                    fprintf(stderr, "%s item %zu at %d%%: expected offset %d,0 size %dx%d, got %d,%d %dx%d\n",
                            grid->classes, count, scale * 100, offset * scale, w * scale, h * scale,
                            box ? box->x - parent->x : -9999, box ? box->y - parent->y : -9999,
                            box ? box->w : -1, box ? box->h : -1);
                    ++errors;
                }
                offset += w;
                ++count;
                ++items;
            }
            size_t expected_count = !strcmp(grid->classes, "grid gridMaxFlexContent") ? 1u :
                (!strcmp(grid->classes, "grid gridRespectProportions") ||
                 !strcmp(grid->classes, "grid gridRespectBaseSizeProportions") ||
                 !strcmp(grid->classes, "grid gridRespectBaseSizeBeforeProportions")) ? 3u : 2u;
            assert(count == expected_count);
        }
        assert(grids == 14 && items == 28);
    }
    sb_view_destroy(v);
    if (errors) fprintf(stderr, "%d WPT minmax subset geometry mismatches\n", errors);
    else puts("WPT minmax subset: 14 grids, 28 items at 100% and 200%");
    return errors ? 1 : 0;
}
