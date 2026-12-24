#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Selected child annotations from pinned WPT revision
 * 146d8da75992b51c71af28aedcd679e6bb26761c. Original fixture CSS and grid
 * element bytes are retained; grid.css support is narrowed below. Synthetic
 * scalable Ahem-equivalent metrics are used. The original inline-block div
 * supplies a fixed intrinsic contribution. Only child geometry is checked. */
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
    assert(!"missing WPT annotation");
    return 0;
}
static const sb_command *clip(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_PUSH_CLIP)
            return &v->layout.commands[i];
    return NULL;
}
static int run_case(const char *source, const char *selector, int occurrence, int wrapper_width, int children,
                    const int *widths) {
    const char *style = strstr(source, "<style>");
    assert(style);
    const char *style_end = strstr(style, "</style>");
    assert(style_end);
    style_end += strlen("</style>");
    const char *element = source;
    for (int i = 0; i <= occurrence; ++i) {
        element = strstr(element, selector);
        assert(element);
        if (i < occurrence)
            element += strlen(selector);
    }
    const char *end = element;
    /* Count nested divs in these upstream fragments. Some items contain
     * an extra fixed-width child, others contain only text. */
    int depth = 0;
    do {
        const char *open = strstr(end, "<div");
        const char *close = strstr(end, "</div>");
        assert(close);
        if (open && open < close) { ++depth; end = open + 4; }
        else { --depth; end = close + 6; }
    } while (depth > 0);
    const char support[] = "<style>.grid{display:grid}.sizedToGridArea{font-size:10px;line-height:10px;"
                           "width:100%;height:100%}.firstRowFirstColumn{grid-column:1;grid-row:1}"
                           ".firstRowSecondColumn{grid-column:2;grid-row:1}</style>";
    char html[16384];
    int n = snprintf(html, sizeof html, "%s%.*s<div style='width:%dpx;height:10px'>%.*s</div>", support,
                     (int)(style_end - style), style, wrapper_width, (int)(end - element), element);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    size_t nodes[4], count = 0;
    for (size_t i = 0; i < v->doc.count; ++i) {
        const sb_node *node = &v->doc.nodes[i];
        for (const sb_attr *a = node->attributes; a; a = a->next)
            if (!strcmp(a->name, "data-expected-width")) {
                assert(count < 4);
                nodes[count++] = i;
            }
    }
    assert(count == (size_t)children);
    for (int i = 0; i < children; ++i) {
        const sb_node *node = &v->doc.nodes[nodes[i]];
        assert(expected(node, "data-expected-width") == widths[i] &&
               expected(node, "data-expected-height") == 50);
    }
    int errors = 0;
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, 500 * z));
        for (int i = 0; i < children; ++i) {
            const sb_node *node = &v->doc.nodes[nodes[i]];
            assert(node->style.width == -100 && node->style.height == -10001 && node->style.font_size == 10);
            const sb_command *box = clip(v, nodes[i]);
            if (!box || box->w != widths[i] * z || box->h != 50 * z) {
                fprintf(stderr, "%s occurrence %d child %d zoom %d expected %dx%d got %dx%d\n", selector,
                        occurrence, i, z * 100, widths[i] * z, 50 * z, box ? box->w : -1, box ? box->h : -1);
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
                     "%s/css/css-grid/grid-definition/flex-content-resolution-columns-002.html", argv[1]);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(source, 1, sizeof source - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    source[length] = 0;
    const int a[] = {40, 100, 100, 20}, b[] = {40, 100, 200, 40}, c[] = {40, 100, 200, 60};
    const int half[] = {200, 20}, zero[] = {40, 80};
    const char *mixed = "<div class=\"grid gridWithNonFlexingItems\"";
    int errors = run_case(source, mixed, 0, 220, 4, a);
    errors += run_case(source, mixed, 1, 380, 4, b);
    errors += run_case(source, mixed, 2, 400, 4, c);
    errors += run_case(source, "<div class=\"grid gridWithIntrinsicSizeBiggerThanFlex\"", 0, 220, 2, half);
    errors += run_case(source, "<div class=\"grid gridShrinkBelowItemsIntrinsicSize\"", 0, 120, 2, zero);
    const char *maximum = "<div class=\"grid gridMaxMaxContent\"";
    errors += run_case(source, maximum, 0, 10, 2, (int[]){10, 10});
    errors += run_case(source, maximum, 1, 40, 2, (int[]){30, 10});
    errors += run_case(source, maximum, 2, 110, 2, (int[]){50, 60});
    if (errors)
        fprintf(stderr, "%d WPT flexible column geometry mismatches\n", errors);
    else
        puts("WPT flexible column subset: 22 children at 100% and 200%");
    return errors ? 1 : 0;
}
