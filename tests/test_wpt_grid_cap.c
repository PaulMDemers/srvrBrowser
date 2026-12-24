#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Selected original gridMinMinContent child annotations from the pinned
 * flex-content-resolution-{columns,rows}-002.html fixtures at WPT revision
 * 146d8da75992b51c71af28aedcd679e6bb26761c. Fixture inline CSS and the
 * selected grid/children are retained; wrapper sizes and only the required
 * grid.css declarations are reproduced. A scalable deterministic 10px
 * advance and 10px line height approximate Ahem. This adapter does not run the
 * original testharness or load Ahem. It also checks selected parent
 * annotations from grid-intrinsic-width-minmax-tracks-001.html. */
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size, size, 0};
}
static void read_file(const char *root, int row, char *out, size_t capacity) {
    char filename[2048];
    int n = snprintf(filename, sizeof filename,
                     "%s/css/css-grid/grid-definition/flex-content-resolution-%s-002.html", root,
                     row ? "rows" : "columns");
    assert(n > 0 && (size_t)n < sizeof filename);
    FILE *f = fopen(filename, "rb");
    assert(f);
    size_t length = fread(out, 1, capacity - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    out[length] = 0;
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
static int run_case(const char *source, int row, int which) {
    const int col_width[][2] = {{10, 20}, {10, 30}, {60, 50}};
    const int row_height[][2] = {{10, 20}, {20, 50}, {10, 30}, {10, 30}, {60, 50}, {20, 50}};
    const int col_wrapper[] = {10, 40, 110};
    const int row_wrapper[] = {10, 10, 40, 40, 110, 110};
    const char *style = strstr(source, "<style>");
    assert(style);
    const char *style_end = strstr(style, "</style>");
    assert(style_end);
    style_end += strlen("</style>");
    const char *selector = "<div class=\"grid gridMinMinContent\"";
    const char *element = source;
    for (int i = 0; i <= which; ++i) {
        element = strstr(element, selector);
        assert(element);
        if (i < which)
            element += strlen(selector);
    }
    const char *end = element;
    for (int i = 0; i < 3; ++i) {
        end = strstr(end, "</div>");
        assert(end);
        end += strlen("</div>");
    }
    const char support[] = "<style>.grid{display:grid}.sizedToGridArea{font-size:10px;line-height:10px;"
                           "width:100%;height:100%}.firstRowFirstColumn{grid-column:1;grid-row:1}"
                           ".firstRowSecondColumn{grid-column:2;grid-row:1}.secondRowFirstColumn{grid-column:"
                           "1;grid-row:2}</style>";
    char html[16384];
    int n = snprintf(html, sizeof html, "%s%.*s<div style='width:%dpx;height:%dpx'>%.*s</div>", support,
                     (int)(style_end - style), style, row ? (which == 3 ? 200 : 10) : col_wrapper[which],
                     row ? row_wrapper[which] : 10, (int)(end - element), element);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    size_t nodes[2], count = 0;
    for (size_t i = 0; i < v->doc.count; ++i) {
        const sb_node *node = &v->doc.nodes[i];
        for (const sb_attr *a = node->attributes; a; a = a->next)
            if (!strcmp(a->name, "data-expected-width")) {
                assert(count < 2);
                nodes[count++] = i;
            }
    }
    assert(count == 2);
    for (int i = 0; i < 2; ++i) {
        const sb_node *child = &v->doc.nodes[nodes[i]];
        assert(expected(child, "data-expected-width") == (row ? 50 : col_width[which][i]));
        assert(expected(child, "data-expected-height") == (row ? row_height[which][i] : 50));
    }
    int errors = 0;
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, 300 * z));
        for (int i = 0; i < 2; ++i) {
            const sb_node *child = &v->doc.nodes[nodes[i]];
            assert(child->style.width == -100 && child->style.height == -10001 &&
                   child->style.font_size == 10);
            int width = (row ? 50 : col_width[which][i]) * z;
            int height = (row ? row_height[which][i] : 50) * z;
            const sb_command *box = clip(v, nodes[i]);
            if (!box || box->w != width || box->h != height) {
                fprintf(stderr, "%s case %d child %d zoom %d expected %dx%d got %dx%d\n",
                        row ? "rows" : "columns", which, i, z * 100, width, height, box ? box->w : -1,
                        box ? box->h : -1);
                ++errors;
            }
        }
    }
    sb_view_destroy(v);
    return errors;
}
static int intrinsic_case(const char *source, const char *selector, int occurrence, int width) {
    const char *style = strstr(source, "<style>");
    assert(style);
    const char *style_end = strstr(style, "</style>");
    assert(style_end);
    style_end += strlen("</style>");
    const char *element = strstr(source, selector);
    assert(element);
    if (occurrence) element = strstr(element + strlen(selector), selector);
    assert(element);
    const char *end = element;
    for (int i = 0; i < 3; ++i) {
        end = strstr(end, "</div>");
        assert(end);
        end += strlen("</div>");
    }
    const char *first = strstr(element, "<div class=\"firstRowFirstColumn");
    const char *second = strstr(element, "<div class=\"firstRowSecondColumn");
    assert(first && second && first < second && second < end);
    const char *text = strstr(selector, "gridFixedMinContent") ? "XXXXX XXXXX" : "XX XX XX";
    const char *left = strstr(first, text), *right = strstr(second, text);
    assert(left && left < second && right && right < end);
    const char *margin = strstr(first, " margins");
    assert((margin && margin < end) == (occurrence != 0));
    const char support[] = "<style>.grid{display:grid}.firstRowFirstColumn{grid-column:1;grid-row:1}"
                           ".firstRowSecondColumn{grid-column:2;grid-row:1}.min-content{width:min-content}"
                           ".max-content{width:max-content}</style>";
    char html[16384];
    int n = snprintf(html, sizeof html, "%s%.*s<style>.grid{font-size:10px;line-height:10px}</style>%.*s",
                     support, (int)(style_end - style), style, (int)(end - element), element);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    size_t grid = 0, count = 0;
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].tag, "div")) {
            if (!count)
                grid = i;
            ++count;
        }
    assert(count == 3);
    assert(expected(&v->doc.nodes[grid], "data-expected-width") == width &&
           expected(&v->doc.nodes[grid], "data-expected-height") == 10);
    int errors = 0;
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, 300 * z));
        assert(v->doc.nodes[grid].style.font_size == 10);
        const sb_command *box = clip(v, grid);
        if (!box || box->w != width * z || box->h != 10 * z) {
            fprintf(stderr, "intrinsic parent %s zoom %d expected %dx%d got %dx%d\n", selector, z * 100,
                    width * z, 10 * z, box ? box->w : -1, box ? box->h : -1);
            ++errors;
        }
    }
    sb_view_destroy(v);
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    char source[32768];
    int errors = 0;
    for (int row = 0; row < 2; ++row) {
        read_file(argv[1], row, source, sizeof source);
        for (int i = 0; i < (row ? 6 : 3); ++i)
            errors += run_case(source, row, i);
    }
    char filename[2048];
    int n = snprintf(filename, sizeof filename,
                     "%s/css/css-grid/layout-algorithm/grid-intrinsic-width-minmax-tracks-001.html", argv[1]);
    assert(n > 0 && (size_t)n < sizeof filename);
    FILE *f = fopen(filename, "rb");
    assert(f);
    size_t length = fread(source, 1, sizeof source - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    source[length] = 0;
    /* The second group contains a single item with horizontal margins.
     * Keep the original grid bytes, including the annotated size. */
    const struct { const char *classes; int first, margins; } cases[] = {
        {"grid gridMinContentFixed min-content", 40, 0},
        {"grid gridMinContentFixed max-content", 80, 0},
        {"grid gridFixedMinContent min-content", 60, 60},
        {"grid gridFixedMinContent max-content", 100, 160},
        {"grid gridFixedMaxContent min-content", 80, 80},
        {"grid gridFixedMaxContent max-content", 160, 220},
        {"min-content grid gridMinContentFixed minWidth70", 70, 0},
        {"max-content grid gridMinContentFixed maxWidth20", 20, 0},
        {"min-content grid gridFixedMinContent minWidth70", 70, 0},
        {"max-content grid gridFixedMinContent maxWidth20", 20, 0},
        {"min-content grid gridFixedMaxContent minWidth70", 80, 0},
        {"max-content grid gridFixedMaxContent maxWidth20", 20, 0}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char selector[128];
        int len = snprintf(selector, sizeof selector, "<div class=\"%s\"", cases[i].classes);
        assert(len > 0 && (size_t)len < sizeof selector);
        errors += intrinsic_case(source, selector, 0, cases[i].first);
        if (cases[i].margins) errors += intrinsic_case(source, selector, 1, cases[i].margins);
    }
    if (errors)
        fprintf(stderr, "%d WPT fixed-max grid geometry mismatches\n", errors);
    else
        puts("WPT fixed-max subset: 18 children and 16 intrinsic parents at 100% and 200%");
    return errors ? 1 : 0;
}
