#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Adapt the original testharness width assertions to layout geometry; the WPT
 * page and its inline CSS are unchanged and no WPT JavaScript is executed. */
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
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    char path[2048], html[8192];
    int n = snprintf(path, sizeof path, "%s/css/css-grid/grid-tracks-fractional-fr.html", argv[1]);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(html, 1, sizeof html - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    html[length] = 0;
    int widths[3];
    const char *cursor = html;
    for (size_t i = 0; i < 3; ++i) {
        cursor = strstr(cursor, "assert_equals(");
        assert(cursor);
        char name;
        assert(sscanf(cursor, "assert_equals(%c.getBoundingClientRect().width, %d);",
                      &name, &widths[i]) == 2 && name == 'a' + (int)i);
        ++cursor;
    }
    assert(!strstr(cursor, "assert_equals("));
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length));
    size_t grid = 0, children[3], count = 0;
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].id, "target")) {
            assert(!grid);
            grid = i;
        }
    assert(grid);
    for (size_t i = v->doc.nodes[grid].first; i; i = v->doc.nodes[i].next) {
        if (!v->doc.nodes[i].tag) continue;
        assert(count < 3 && !strcmp(v->doc.nodes[i].tag, "div"));
        children[count++] = i;
    }
    assert(count == 3);
    int errors = 0;
    for (int scale = 1; scale <= 2; ++scale) {
        assert(!sb_view_set_zoom(v, scale * 100) && !sb_view_layout(v, 800 * scale));
        const sb_command *parent = clip(v, grid);
        assert(parent);
        int offset = 0;
        for (size_t i = 0; i < 3; ++i) {
            const sb_command *item = clip(v, children[i]);
            if (!item || item->w != widths[i] * scale || item->x != parent->x + offset * scale) {
                fprintf(stderr, "fractional-fr item %zu at %d%%: expected offset %d width %d, got %d width %d\n",
                        i, scale * 100, offset * scale, widths[i] * scale,
                        item ? item->x - parent->x : -9999, item ? item->w : -1);
                ++errors;
            }
            offset += widths[i];
        }
    }
    sb_view_destroy(v);
    if (errors) fprintf(stderr, "%d WPT fractional-grid mismatches\n", errors);
    else puts("WPT fractional-grid widths passed at 100% and 200%");
    return errors ? 1 : 0;
}
