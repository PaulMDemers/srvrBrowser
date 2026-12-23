#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Geometry-only adapters for six empty fixed/fixed minmax grids in WPT
 * revision 146d8da75992b51c71af28aedcd679e6bb26761c. Each document contains
 * the fixture's inline CSS and one unchanged selected element; scripts, text,
 * other cases, and vertical writing are outside this subset. For the first
 * fixture, the three external support declarations used here are reproduced
 * below: grid.css's display:grid and width-keyword-classes.css's
 * width:max-content and width:min-content. Their background/font declarations do not affect these
 * empty grids. The second fixture's float and height:max-content or height:min-content are retained. */
static void read_file(const char *root, const char *path, char *out, size_t capacity) {
    char filename[2048];
    int n = snprintf(filename, sizeof filename, "%s/%s", root, path);
    assert(n > 0 && (size_t)n < sizeof filename);
    FILE *f = fopen(filename, "rb");
    assert(f);
    size_t length = fread(out, 1, capacity - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    out[length] = 0;
}
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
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
static const sb_command *clip(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_PUSH_CLIP)
            return &v->layout.commands[i];
    return NULL;
}
static int run_case(const char *html, const char *selector, const char *label,
                    int width, int height, int support) {
    const char *style = strstr(html, "<style>");
    assert(style);
    const char *style_end = strstr(style, "</style>");
    assert(style_end);
    style_end += strlen("</style>");
    const char *element = strstr(html, selector);
    assert(element);
    const char *end = strstr(element, "</div>");
    assert(end && !memchr(element + 1, '<', (size_t)(end - element - 1)));
    end += strlen("</div>");
    char adapted[16384];
    int length = snprintf(adapted, sizeof adapted, "%s%.*s%.*s",
                          support ? "<style>.grid { display: grid; } .max-content { width: max-content; } .min-content { width: min-content; }</style>" : "",
                          (int)(style_end - style), style,
                          (int)(end - element), element);
    assert(length > 0 && (size_t)length < sizeof adapted);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, adapted, (size_t)length));
    size_t selected = 0, index = 0;
    for (size_t i = 0; i < v->doc.count; ++i) {
        const sb_node *node = &v->doc.nodes[i];
        if (node->tag && !strcmp(node->tag, "div")) {
            ++selected;
            index = i;
        }
    }
    assert(selected == 1);
    const sb_node *node = &v->doc.nodes[index];
    assert(expected(node, "data-expected-width") == width);
    assert(expected(node, "data-expected-height") == height);
    int errors = 0;
    for (int scale = 1; scale <= 2; ++scale) {
        assert(!sb_view_set_zoom(v, scale * 100) && !sb_view_layout(v, 800 * scale));
        const sb_command *box = clip(v, index);
        if (!box || box->w != width * scale || box->h != height * scale) {
            fprintf(stderr, "%s at %d%%: expected %dx%d, got %dx%d\n", label, scale * 100,
                    width * scale, height * scale, box ? box->w : -1, box ? box->h : -1);
            ++errors;
        }
    }
    sb_view_destroy(v);
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    char html[32768];
    int errors = 0;
    read_file(argv[1], "css/css-grid/layout-algorithm/grid-intrinsic-width-minmax-tracks-001.html", html, sizeof html);
    errors += run_case(html, "<div class=\"grid gridFixedFixed max-content\"", "fixed max-content", 80, 10, 1);
    errors += run_case(html, "<div class=\"max-content grid gridFixedFixed maxWidth20\"", "fixed max-content max-width", 20, 10, 1);
    errors += run_case(html, "<div class=\"grid gridFixedFixed min-content\"", "fixed min-content", 60, 10, 1);
    errors += run_case(html, "<div class=\"min-content grid gridFixedFixed minWidth70\"", "fixed min-content min-width", 70, 10, 1);
    read_file(argv[1], "css/css-grid/grid-model/grid-container-sizing-constraints-001.html", html, sizeof html);
    /* First occurrence is the horizontal-writing case; later copies are vertical. */
    errors += run_case(html, "<div class=\"grid max-content grid-columns-minmax-50-100 grid-rows-minmax-50-100\"", "fixed sizing constraints", 100, 100, 0);
    errors += run_case(html, "<div class=\"grid min-content grid-columns-minmax-100-200 grid-rows-minmax-50-100\"", "fixed min-content sizing constraints", 100, 100, 0);
    if (errors) fprintf(stderr, "%d WPT fixed minmax geometry mismatches\n", errors);
    else puts("WPT fixed minmax subset: 6 grids at 100% and 200%");
    return errors ? 1 : 0;
}
