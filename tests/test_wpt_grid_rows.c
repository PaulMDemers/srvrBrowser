#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Selected WPT geometry annotations, pinned revision
 * 146d8da75992b51c71af28aedcd679e6bb26761c. Original fixture CSS and element
 * bytes are retained; support rules are narrowed below. Deterministic scalable
 * Ahem-equivalent metrics and longhand font declarations replace font loading
 * and unsupported shorthand, not the full upstream testharness. */
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size, size, 0};
}
static void read_file(const char *root, const char *name, char *out, size_t cap) {
    char path[2048];
    int n = snprintf(path, sizeof path, "%s/css/css-grid/layout-algorithm/%s", root, name);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(out, 1, cap - 1, f);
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
static int run_case(const char *source, int margin, int occurrence) {
    const char *style = strstr(source, "<style>");
    assert(style);
    const char *style_end = strstr(style, "</style>");
    assert(style_end);
    style_end += strlen("</style>");
    const char *selector =
        margin ? "<div class=\"grid fit-content\"" : "<div class=\"grid gridAutoContent\">";
    const char *element = source;
    for (int i = 0; i <= occurrence; ++i) {
        element = strstr(element, selector);
        assert(element);
        if (i < occurrence)
            element += strlen(selector);
    }
    const char *end = element;
    for (int i = 0; i < (margin ? 5 : 2); ++i) {
        end = strstr(end, "</div>");
        assert(end);
        end += strlen("</div>");
    }
    const char support[] =
        "<style>.grid{display:grid}.constrainedContainer{width:10px;height:10px}"
        ".firstRowFirstColumn{grid-column:1;grid-row:1}.firstRowSecondColumn{grid-column:2;grid-row:1}"
        ".secondRowFirstColumn{grid-column:1;grid-row:2}.secondRowSecondColumn{grid-column:2;grid-row:2}"
        ".fit-content{width:fit-content}</style>";
    char html[16384];
    const char *wrapper = margin            ? "width:200px"
                          : occurrence == 0 ? "width:10px;height:10px"
                                            : "width:40px;height:10px";
    int n = snprintf(html, sizeof html,
                     "%s%.*s<style>.firstRowFirstColumn{font-size:10px;line-height:10px}</style>"
                     "<div style='%s'>%.*s</div>",
                     support, (int)(style_end - style), style, wrapper, (int)(end - element), element);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    size_t nodes[6], count = 0;
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].tag, "div")) {
            assert(count < 6);
            nodes[count++] = i;
        }
    assert(count == (size_t)(margin ? 6 : 3));
    const sb_node *target = &v->doc.nodes[nodes[margin ? 1 : 2]];
    int width = margin ? 40 : 50, height = margin ? 120 : occurrence == 2 ? 60 : 30;
    assert(expected(target, "data-expected-width") == width &&
           expected(target, "data-expected-height") == height);
    int errors = 0;
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, 300 * z));
        const sb_node *grid = &v->doc.nodes[nodes[1]];
        assert(grid->style.grid_row_count == (margin ? 2 : 1) && grid->style.grid_rows[0] == SB_GRID_AUTO);
        if (margin)
            assert(grid->style.grid_rows[1] == SB_GRID_AUTO);
        else
            assert(target->style.width == -100 && target->style.height == -10001 &&
                   target->style.font_size == 10);
        const sb_command *box = clip(v, nodes[margin ? 1 : 2]);
        if (!box || box->w != width * z || box->h != height * z) {
            fprintf(stderr, "%s case %d zoom %d expected %dx%d got %dx%d\n", margin ? "margin" : "text",
                    occurrence, z * 100, width * z, height * z, box ? box->w : -1, box ? box->h : -1);
            ++errors;
        }
    }
    sb_view_destroy(v);
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    char source[32768];
    int errors = 0;
    read_file(argv[1], "grid-auto-rows-content-resolution-001.html", source, sizeof source);
    for (int i = 0; i < 3; ++i)
        errors += run_case(source, 0, i);
    read_file(argv[1], "grid-item-margin-auto-columns-rows-001.html", source, sizeof source);
    errors += run_case(source, 1, 0);
    if (errors)
        fprintf(stderr, "%d WPT auto row geometry mismatches\n", errors);
    else
        puts("WPT auto row subset: 4 selected grids at 100% and 200%");
    return errors ? 1 : 0;
}
