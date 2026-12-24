#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Read the original WPT as inert HTML. In a second pass, zero-size
 * cross-axis probes expose internal grid lines without a CSSOM API. */
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size, size, 0};
}

static const sb_command *box(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_PUSH_CLIP && v->layout.commands[i].node == node)
            return &v->layout.commands[i];
    assert(!"missing grid box");
    return NULL;
}

static int check(sb_view *v, int rows, int zoom, int probes) {
    const char *id = rows ? "rows" : "columns";
    size_t grid = 0;
    while (grid < v->doc.count && (!v->doc.nodes[grid].id || strcmp(v->doc.nodes[grid].id, id))) ++grid;
    assert(grid < v->doc.count);
    const sb_command *parent = box(v, grid);
    const int expected[][4] = {{0,0,100,10}, {50,10,300,10}, {0,0,100,0}, {0,0,225,0}};
    int failures = parent->w != (rows ? 100 : 350) * zoom || parent->h != (rows ? 350 : 20) * zoom;
    int n = 0;
    for (size_t i = v->doc.nodes[grid].first; i; i = v->doc.nodes[i].next) {
        if (!v->doc.nodes[i].tag || strcmp(v->doc.nodes[i].tag, "div")) continue;
        assert(n < 4);
        const sb_command *child = box(v, i);
        int rect[] = {child->x - parent->x, child->y - parent->y, child->w, child->h};
        for (int j = 0; j < 4; ++j) {
            int want = expected[n][j ^ rows] * zoom;
            if (rect[j] != want) {
                fprintf(stderr, "%s child %d component %d at %d%% expected %d got %d\n",
                        id, n + 1, j, zoom * 100, want, rect[j]);
                ++failures;
            }
        }
        ++n;
    }
    assert(n == (probes ? 4 : 2));
    return failures;
}

static void insert(char *html, size_t capacity, const char *id, const char *probes) {
    char *grid = strstr(html, id);
    assert(grid);
    char *end = strstr(grid, "\n</div>");
    assert(end && strlen(html) + strlen(probes) < capacity);
    memmove(end + strlen(probes), end, strlen(end) + 1);
    memcpy(end, probes, strlen(probes));
}

int main(int argc, char **argv) {
    assert(argc == 2);
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    char html[8192];
    size_t len = fread(html, 1, sizeof html - 1, file);
    assert(feof(file) && !ferror(file));
    fclose(file);
    html[len] = 0;
    int failures = 0;
    sb_view *v = sb_view_create(measure, NULL, NULL);
    for (int probes = 0; probes <= 1; ++probes) {
        if (probes) {
            insert(html, sizeof html, "<div id=\"columns\">",
                   "<div style='grid-column:1/3;grid-row:1;height:0'></div>"
                   "<div style='grid-column:1/4;grid-row:1;height:0'></div>");
            insert(html, sizeof html, "<div id=\"rows\">",
                   "<div style='grid-row:1/3;grid-column:1;width:0'></div>"
                   "<div style='grid-row:1/4;grid-column:1;width:0'></div>");
        }
        assert(v && !sb_view_load_html(v, html, strlen(html)));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, 100 * z) && !sb_view_layout(v, 480 * z));
            failures += check(v, 0, z, probes);
            failures += check(v, 1, z, probes);
        }
    }
    sb_view_destroy(v);
    printf("WPT grid growth: both axes at two zooms, %d mismatches\n", failures);
    return failures != 0;
}
