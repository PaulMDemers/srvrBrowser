#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Original WPT markup and annotations, with the applicable support rules
 * and deterministic Ahem-like advances. No testharness or network loads. */
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size, size, 0};
}
static int expected(const sb_node *node, const char *name) {
    for (const sb_attr *a = node->attributes; a; a = a->next) {
        if (strcmp(a->name, name)) continue;
        char *end;
        long value = strtol(a->value, &end, 10);
        assert(*a->value && !*end && value >= 0 && value <= 10000);
        return (int)value;
    }
    return -1;
}
static const sb_command *clip(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_PUSH_CLIP)
            return &v->layout.commands[i];
    return NULL;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    char source[32768], html[16384];
    size_t len = fread(source, 1, sizeof source - 1, file);
    assert(feof(file) && !ferror(file));
    fclose(file);
    source[len] = 0;
    const char *style = strstr(source, "<style>");
    const char *end = strstr(source, "</style>");
    const char *start = strstr(source, "<div class=\"constrainedContainer\">");
    assert(style && end && start && style < end && end < start);
    end += strlen("</style>");
    const char *last = strstr(start, "<div class=\"grid gridMinMaxMin\">");
    assert(last);
    while (last > start && strncmp(last, "</div>", 6)) --last;
    assert(last > start);
    last += strlen("</div>");
    const char support[] =
        "<style>.grid{display:grid}.constrainedContainer{width:10px;height:10px}"
        ".sizedToGridArea{font-size:10px;line-height:10px;width:100%;height:100%}"
        ".firstRowBothColumn{grid-row:1;grid-column:1/-1}.firstRowFirstColumn{grid-row:1;grid-column:1}"
        ".firstRowSecondColumn{grid-row:1;grid-column:2}.bothRowBothColumn{grid-row:1/-1;grid-column:1/-1}"
        ".secondRowFirstColumn{grid-row:2;grid-column:1}.secondRowSecondColumn{grid-row:2;grid-column:2}"
        ".justifyContentStart{justify-content:start}</style>";
    int n = snprintf(html, sizeof html, "%s%.*s%.*s", support, (int)(end-style), style, (int)(last-start), start);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    int failures = 0;
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, 320 * z));
        int count = 0;
        for (size_t i = 0; i < v->doc.count; ++i) {
            const sb_node *node = &v->doc.nodes[i];
            int w = expected(node, "data-expected-width");
            if (w < 0) continue;
            int h = expected(node, "data-expected-height");
            assert(h >= 0);
            ++count;
            const sb_command *box = clip(v, i);
            if (!box || box->w != w * z || box->h != h * z) {
                fprintf(stderr, "child %d at %d%% expected %dx%d got %dx%d\n", count,
                        z * 100, w * z, h * z, box ? box->w : -1, box ? box->h : -1);
                ++failures;
            }
        }
        assert(count == 28);
    }
    sb_view_destroy(v);
    printf("WPT grid spans: 8 grids, 28 annotated children at two zooms, %d mismatches\n", failures);
    return failures != 0;
}
