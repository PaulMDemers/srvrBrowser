#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Adapter-derived geometry using original fixed track declarations from two
 * pinned WPT fit-content reftest references, not original WPT assertions or
 * a full reftest. The test extracts their track and gap declarations with two
 * adapter-authored empty cells, avoiding the original spanning text and markers. */
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size / 2, size, 0};
}
static const sb_command *fill(sb_view *v, const char *id) {
    for (size_t n = 0; n < v->doc.count; ++n)
        if (!strcmp(v->doc.nodes[n].id, id))
            for (size_t i = 0; i < v->layout.count; ++i)
                if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL)
                    return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void read_grid(const char *root, const char *axis, const char *suffix,
                      char *source, size_t capacity) {
    char path[2048];
    int n = snprintf(path, sizeof path,
                     "%s/css/css-grid/grid-definition/grid-template-%s-fit-content-001%s.html",
                     root, axis, suffix);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t size = fread(source, 1, capacity - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    source[size] = 0;
}

static void run_case(const char *root, int row, int unequal) {
    char source[16384];
    read_grid(root, row ? "rows" : "columns", "-ref", source, sizeof source);
    int n;
    char original[128];
    n = snprintf(original, sizeof original, "grid-template-%s: %s;", row ? "rows" : "columns",
                 unequal ? "12.5px 82.5px" : "47.5px 47.5px");
    assert(n > 0 && (size_t)n < sizeof original);
    const char *declaration = strstr(source, original);
    assert(declaration);
    int occurrences = 0;
    for (const char *p = source; (p = strstr(p, original)); p += strlen(original))
        ++occurrences;
    assert(occurrences == (row && !unequal ? 2 : 1));
    const char *gap_name = row ? "grid-row-gap:" : "grid-column-gap:";
    const char *gap = strstr(source, gap_name);
    assert(gap && !strstr(gap + strlen(gap_name), gap_name));
    gap += strlen(gap_name);
    const char *gap_end = strchr(gap, ';');
    assert(gap_end && gap_end > gap);
    char html[512];
    n = snprintf(html, sizeof html,
                 "<div style='display:grid;width:%dpx;height:%dpx;%.*sgrid-template-%s:10px;"
                 "%s-gap:%.*s;place-content:start'><div id=a style='background:red'></div>"
                 "<div id=b style='background:blue'></div></div>",
                 row ? 10 : 100, row ? 100 : 10, (int)strlen(original), declaration, row ? "columns" : "rows",
                 row ? "row" : "column", (int)(gap_end - gap), gap);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        const sb_command *a = fill(v, "a"), *b = fill(v, "b");
        int first = unequal ? (z == 1 ? 13 : 25) : (z == 1 ? 48 : 95);
        int second = unequal ? (z == 1 ? 18 : 35) : (z == 1 ? 53 : 105);
        assert((row ? a->y : a->x) == 0 && (row ? a->h : a->w) == first);
        assert((row ? b->y : b->x) == second && (row ? b->h : b->w) == 100 * z - second);
    }
    sb_view_destroy(v);
}
/* Match the seven single-column, non-spanning text examples to the same
 * ordinal grids in the pinned reference. Ahem's advance is one em. Only
 * the item geometry is compared, excluding markers and surrounding floats. */
static sb_metrics ahem(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size, size, 0};
}

static void fit_columns(const char *root) {
    char source[16384], reference[16384];
    read_grid(root, "columns", "", source, sizeof source);
    read_grid(root, "columns", "-ref", reference, sizeof reference);
    const char *names[] = {"fc0", "fc40", "fc80", "fc0p", "fc30p", "fc90p", "fc110"};
    const int widths[] = {30, 40, 80, 30, 30, 90, 70};
    sb_view *v = sb_view_create(ahem, NULL, NULL);
    assert(v);
    for (size_t i = 0; i < sizeof widths / sizeof widths[0]; ++i) {
        char needle[80];
        snprintf(needle, sizeof needle, ".%s { ", names[i]);
        const char *rule = strstr(source, needle);
        assert(rule);
        rule += strlen(needle);
        const char *end = strchr(rule, ';');
        assert(end && end - rule < 80);
        snprintf(needle, sizeof needle, "<div class=\"grid %s\">", names[i]);
        const char *grid = strstr(source, needle);
        assert(grid && !strstr(grid + 1, needle));
        const char *example = source, *match = reference;
        do {
            example = strstr(example + 1, "<div class=\"grid");
            match = strstr(match + 1, "<div class=\"grid");
            assert(example && match && example <= grid);
        } while (example != grid);
        const char *tag = strchr(match, '>');
        assert(tag);
        const char *fixed = strstr(match, "grid-template-columns:");
        if (!fixed || fixed >= tag) fixed = tag;
        const char *stop = fixed == tag ? tag : strchr(fixed, ';');
        assert(stop && stop <= tag);
        const char *item = "<div class=\"item\">";
        const char *text = strstr(grid, item), *other = strstr(match, item);
        assert(text && other);
        text += strlen(item);
        other += strlen(item);
        const char *close = strchr(text, '<');
        assert(close && close - text < 32 && !strncmp(text, other, (size_t)(close - text) + 1));
        char html[768];
        int n = snprintf(html, sizeof html,
            "<style>.g{display:grid;width:100px;justify-content:start;font-size:10px}"
            ".g>div{background:cyan}</style>"
            "<div class=g style='%.*s'><div id=a>%.*s</div></div>"
            "<div class=g style='%.*s'><div id=b>%.*s</div></div>",
            (int)(end - rule), rule, (int)(close - text), text,
            (int)(stop - fixed), fixed, (int)(close - text), other);
        assert(n > 0 && (size_t)n < sizeof html);
        assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 220));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            const sb_command *a = fill(v, "a"), *b = fill(v, "b");
            assert(a->w == widths[i] * z && a->w == b->w && a->h == b->h);
        }
    }
    sb_view_destroy(v);
}

int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    for (int row = 0; row < 2; ++row)
        for (int unequal = 0; unequal < 2; ++unequal)
            run_case(argv[1], row, unequal);
    fit_columns(argv[1]);
    puts("WPT fractional reference and fit-content column geometry adapters passed");
    return 0;
}
