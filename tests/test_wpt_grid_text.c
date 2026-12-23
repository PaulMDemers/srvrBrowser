#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Geometry-only adapter for eight selected implicit-auto grid cases from WPT
 * grid-min-max-width-001.html at 146d8da75992b51c71af28aedcd679e6bb26761c.
 * Original selected parent and child element bytes, inline fixture CSS, and
 * both wrapper sizes are preserved. The exact needed support rules from
 * grid.css and width-keyword-classes.css are reproduced below. A deterministic
 * size-per-character measurement approximates Ahem; scripts, font loading,
 * other fixture cases and full WPT harness execution are outside this test. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context; return (sb_metrics){(int)strlen(text) * size, size, 0};
}
static void read_file(const char *root, char *out, size_t capacity) {
    char filename[2048];
    int n = snprintf(filename, sizeof filename, "%s/css/css-grid/grid-model/grid-min-max-width-001.html", root);
    assert(n > 0 && (size_t)n < sizeof filename);
    FILE *f = fopen(filename, "rb"); assert(f);
    size_t length = fread(out, 1, capacity - 1, f);
    assert(feof(f) && !ferror(f)); fclose(f); out[length] = 0;
}
static int expected(const sb_node *node, const char *name) {
    for (const sb_attr *a = node->attributes; a; a = a->next) if (!strcmp(a->name, name)) {
        char *end; long value = strtol(a->value, &end, 10);
        assert(*a->value && !*end && value >= 0 && value <= 10000); return (int)value;
    }
    assert(!"missing WPT annotation"); return 0;
}
static const sb_command *clip(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_PUSH_CLIP)
            return &v->layout.commands[i];
    return NULL;
}
static int run_case(const char *html, const char *selector, int occurrence,
                    int expected_width, int expected_height) {
    const char *style = strstr(html, "<style>"); assert(style);
    const char *style_end = strstr(style, "</style>"); assert(style_end); style_end += strlen("</style>");
    const char *first = strstr(html, selector); assert(first);
    const char *second = strstr(first + strlen(selector), selector); assert(second);
    assert(!strstr(second + strlen(selector), selector));
    const char *element = occurrence ? second : first;
    const char *child_end = strstr(element, "</div>"); assert(child_end);
    const char *end = strstr(child_end + 6, "</div>"); assert(end); end += 6;
    const char *wrapper = occurrence ? "unconstrainedContainer" : "constrainedContainer";
    const char support[] = "<style>.grid{display:grid;background-color:grey}"
        ".firstRowFirstColumn{background-color:blue;grid-column:1;grid-row:1}"
        ".constrainedContainer{width:10px;height:10px}"
        ".unconstrainedContainer{width:1000px;height:1000px}"
        ".sizedToGridArea{font-size:10px;line-height:10px;width:100%;height:100%}"
        ".min-content{width:min-content}.max-content{width:max-content}</style>";
    char adapted[16384];
    int length = snprintf(adapted, sizeof adapted, "%s%.*s<div class='%s'>%.*s</div>",
        support, (int)(style_end-style), style, wrapper, (int)(end-element), element);
    assert(length > 0 && (size_t)length < sizeof adapted);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, adapted, (size_t)length));
    size_t nodes[3], count = 0;
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].tag, "div")) {
            assert(count < 3); nodes[count++] = i;
        }
    assert(count == 3);
    const sb_node *parent = &v->doc.nodes[nodes[1]], *child = &v->doc.nodes[nodes[2]];
    assert(expected(parent,"data-expected-width") == expected_width &&
           expected(parent,"data-expected-height") == expected_height &&
           expected(child,"data-expected-width") == expected_width &&
           expected(child,"data-expected-height") == expected_height);
    int errors = 0;
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, zoom*100) && !sb_view_layout(v, 1200*zoom));
        assert(child->style.width == -100 && child->style.height == -10001);
        for (int i = 1; i <= 2; ++i) {
            const sb_command *box = clip(v,nodes[i]);
            if (!box || box->w != expected_width*zoom || box->h != expected_height*zoom) {
                fprintf(stderr,"%s wrapper=%s node=%s zoom=%d%% expected=%dx%d got=%dx%d\n",
                    selector,wrapper,i == 1 ? "grid" : "child",zoom*100,
                    expected_width*zoom,expected_height*zoom,box ? box->w : -1,box ? box->h : -1);
                ++errors;
            }
        }
    }
    sb_view_destroy(v); return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    char html[32768]; read_file(argv[1],html,sizeof html);
    static const struct { const char *selector; int width, height; } cases[] = {
        {"<div class=\"grid max-content minWidthAutoGrid\"",110,10},
        {"<div class=\"grid min-content minWidthAutoGrid\"",100,20},
        {"<div class=\"grid max-content maxWidthAutoGrid\"",100,20},
        {"<div class=\"grid min-content maxWidthAutoGrid\"",60,20}
    };
    int errors = 0;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        for (int context = 0; context < 2; ++context)
            errors += run_case(html,cases[i].selector,context,cases[i].width,cases[i].height);
    if (errors) fprintf(stderr,"%d WPT grid text geometry mismatches\n",errors);
    else puts("WPT grid text subset: 8 grids and children at 100% and 200%");
    return errors ? 1 : 0;
}
