#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Four parent-only geometry annotations from the pinned WPT fixture.
 * Preserve inline CSS and both selected child elements. The support rules
 * below are the needed grid.css/width-keyword-classes.css subset. Ahem is
 * approximated by deterministic 10px-per-character metrics. The longhand
 * font size and line height reproduce the unsupported Ahem font shorthand; this is not a
 * full font or testharness execution. */
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size, size, 0};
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
    assert(!"missing annotation");
    return 0;
}
static const sb_command *clip(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_PUSH_CLIP)
            return &v->layout.commands[i];
    return NULL;
}
static int run_case(const char *html, const char *selector, int width) {
    const char *style = strstr(html, "<style>");
    assert(style);
    const char *style_end = strstr(style, "</style>");
    assert(style_end);
    style_end += strlen("</style>");
    const char *element = strstr(html, selector);
    assert(element && !strstr(element + strlen(selector), selector));
    const char *end = element;
    for (int i = 0; i < 3; ++i) {
        end = strstr(end, "</div>");
        assert(end);
        end += strlen("</div>");
    }
    const char *first_child = strstr(element, "<div class=\"firstRowFirstColumn\">XX XX XX</div>");
    const char *second_child = strstr(element, "<div class=\"firstRowSecondColumn\">XX XX XX</div>");
    assert(first_child && second_child && first_child < second_child && second_child < end);
    const char support[] = "<style>.grid{display:grid;background-color:grey}"
                           ".firstRowFirstColumn{grid-column:1;grid-row:1;background-color:blue}"
                           ".firstRowSecondColumn{grid-column:2;grid-row:1;background-color:lime}"
                           ".min-content{width:min-content}.max-content{width:max-content}</style>";
    char adapted[16384];
    int length =
        snprintf(adapted, sizeof adapted, "%s%.*s<style>.grid{font-size:10px;line-height:10px}</style>%.*s",
                 support, (int)(style_end - style), style, (int)(end - element), element);
    assert(length > 0 && (size_t)length < sizeof adapted);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, adapted, (size_t)length));
    size_t nodes[3], count = 0;
    for (size_t i = 0; i < v->doc.count; ++i) {
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].tag, "div")) {
            assert(count < 3);
            nodes[count++] = i;
        }
    }
    assert(count == 3);
    const sb_node *grid = &v->doc.nodes[nodes[0]];
    assert(expected(grid, "data-expected-width") == width && expected(grid, "data-expected-height") == 10);
    int errors = 0;
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, 800 * zoom));
        assert(grid->style.font_size == 10);
        assert(grid->style.grid_count == 2 && grid->style.grid_columns[0] == SB_GRID_AUTO &&
               grid->style.grid_columns[1] == SB_GRID_AUTO && grid->style.grid_row_count == 1);
        const sb_command *box = clip(v, nodes[0]);
        if (!box || box->w != width * zoom || box->h != 10 * zoom) {
            fprintf(stderr, "%s zoom=%d: expected %dx%d got %dx%d\n", selector, zoom * 100, width * zoom,
                    10 * zoom, box ? box->w : -1, box ? box->h : -1);
            ++errors;
        }
    }
    sb_view_destroy(v);
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    char path[2048], html[32768];
    int n = snprintf(path, sizeof path,
                     "%s/css/css-grid/layout-algorithm/grid-intrinsic-width-minmax-tracks-001.html", argv[1]);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t size = fread(html, 1, sizeof html - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    html[size] = 0;
    static const struct {
        const char *selector;
        int width;
    } cases[] = {{"<div class=\"grid gridAutoContent min-content\" data-expected-height=\"10\" "
                  "data-expected-width=\"40\"",
                  40},
                 {"<div class=\"grid gridAutoContent max-content\" data-expected-height=\"10\" "
                  "data-expected-width=\"160\"",
                  160},
                 {"<div class=\"min-content grid gridAutoContent minWidth70\"", 70},
                 {"<div class=\"max-content grid gridAutoContent maxWidth20\"", 20}};
    int errors = 0;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        errors += run_case(html, cases[i].selector, cases[i].width);
    if (errors)
        fprintf(stderr, "%d WPT explicit auto geometry mismatches\n", errors);
    else
        puts("WPT explicit auto subset: 4 grids at 100% and 200%");
    return errors ? 1 : 0;
}
