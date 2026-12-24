#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Eleven original annotated grids from pinned WPT revision
 * 146d8da75992b51c71af28aedcd679e6bb26761c, geometry-only adapter.
 * Reproduce needed grid.css rules and approximate Ahem by deterministic
 * scalable 10px advances. Original fixture CSS and child bytes are retained;
 * this does not execute the full WPT harness or load Ahem. */
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size, size, 0};
}
static int expected(const sb_node *node, const char *name) {
    for (const sb_attr *a = node->attributes; a; a = a->next)
        if (!strcmp(a->name, name)) {
            char *end;
            long value = strtol(a->value, &end, 10);
            assert(*a->value && !*end && value >= 0 && value <= 10000);
            return (int)value;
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
static int run_case(const char *source, const char *selector, int which,
                    int wrapper_height, int children, const int *heights) {
    const char *style = strstr(source, "<style>");
    assert(style);
    const char *style_end = strstr(style, "</style>");
    assert(style_end);
    style_end += strlen("</style>");
    const char *element = source;
    for (int i = 0; i <= which; ++i) {
        element = strstr(element, selector);
        assert(element);
        if (i < which)
            element += strlen(selector);
    }
    const char *end = element;
    for (int i = 0; i < children + 1; ++i) {
        end = strstr(end, "</div>");
        assert(end);
        end += strlen("</div>");
    }
    const char support[] = "<style>.grid{display:grid}.sizedToGridArea{font-size:10px;line-height:10px;"
                           "width:100%;height:100%}.firstRowFirstColumn{grid-column:1;grid-row:1}"
                           ".secondRowFirstColumn{grid-column:1;grid-row:2}</style>";
    char html[16384];
    int n = snprintf(html, sizeof html, "%s%.*s<div style='width:10px;height:%dpx'>%.*s</div>", support,
                     (int)(style_end - style), style, wrapper_height, (int)(end - element), element);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    size_t nodes[6], count = 0;
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].tag, "div")) {
            assert(count < 6);
            nodes[count++] = i;
        }
    assert(count == (size_t)children + 2);
    for (int i = 0; i < children; ++i) {
        const sb_node *child = &v->doc.nodes[nodes[i + 2]];
        assert(expected(child, "data-expected-width") == 50 &&
               expected(child, "data-expected-height") == heights[i]);
    }
    int errors = 0;
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, 500 * z));
        for (int i = 0; i < children; ++i) {
            const sb_node *child = &v->doc.nodes[nodes[i + 2]];
            assert(child->style.width == -100 && child->style.height == -10001 &&
                   child->style.font_size == 10);
            const sb_command *box = clip(v, nodes[i + 2]);
            if (!box || box->w != 50 * z || box->h != heights[i] * z) {
                fprintf(stderr, "case %d child %d zoom %d expected %dx%d got %dx%d\n", which, i, z * 100,
                        50 * z, heights[i] * z, box ? box->w : -1, box ? box->h : -1);
                ++errors;
            }
        }
    }
    sb_view_destroy(v);
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    char path[2048], source[32768];
    int n = snprintf(path, sizeof path,
                     "%s/css/css-grid/grid-definition/flex-content-resolution-rows-002.html", argv[1]);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(source, 1, sizeof source - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    source[length] = 0;
    int errors = 0;
    const int heights[][4] = {{40, 40, 60, 20}, {40, 40, 60, 80},   {40, 40, 60, 40},
                              {40, 40, 60, 80}, {40, 100, 60, 200}, {40, 40, 60, 80}};
    const int wrapper_heights[] = {100, 100, 180, 180, 400, 400};
    const char *mixed = "<div class=\"grid gridWithNonFlexingItems\"";
    for (int i = 0; i < 6; ++i)
        errors += run_case(source, mixed, i, wrapper_heights[i], 4, heights[i]);
    const char *maximum = "<div class=\"grid gridMaxMaxContent\"";
    const int sizes[] = {10, 40, 40, 110, 110};
    const int second[] = {10, 30, 10, 100, 10};
    for (int i = 0; i < 5; ++i)
        errors += run_case(source, maximum, i, sizes[i], 2, (int[]){10, second[i]});
    if (errors)
        fprintf(stderr, "%d WPT mixed row geometry mismatches\n", errors);
    else
        puts("WPT mixed row subset: 34 children at 100% and 200%");
    return errors ? 1 : 0;
}
