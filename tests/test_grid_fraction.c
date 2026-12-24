#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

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
static void tracks(const char *definition, int implicit, int count, const int edges[3][4]) {
    for (int row = 0; row < 2; ++row) {
        char html[1536];
        int n =
            snprintf(html, sizeof html,
                     "<div style='display:grid;width:150px;height:150px;place-content:start;"
                     "grid-template-%s:10px;%s%s:%s;%s'>",
                     row ? "columns" : "rows", implicit ? "grid-auto-" : "grid-template-",
                     row ? "rows" : "columns", definition, implicit && !row ? "grid-auto-flow:column" : "");
        assert(n > 0 && (size_t)n < sizeof html);
        size_t used = (size_t)n;
        for (int i = 0; i < count; ++i) {
            n = snprintf(html + used, sizeof html - used, "<div id=n%d style='background:red'></div>", i);
            assert(n > 0 && (size_t)n < sizeof html - used);
            used += (size_t)n;
        }
        assert(used + sizeof "</div>" <= sizeof html);
        strcpy(html + used, "</div>");
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
        const int zooms[] = {100, 150, 200};
        for (int z = 0; z < 3; ++z) {
            assert(!sb_view_set_zoom(v, zooms[z]));
            for (int i = 0; i < count; ++i) {
                char id[8];
                snprintf(id, sizeof id, "n%d", i);
                const sb_command *r = fill(v, id);
                assert((row ? r->y : r->x) == edges[z][i]);
                assert((row ? r->h : r->w) == edges[z][i + 1] - edges[z][i]);
            }
        }
        sb_view_destroy(v);
    }
}
static void auto_height_row_gap(void) {
    const char *styles[] = {"", "grid-auto-flow:column", "height:20px", "min-height:25px"};
    const int heights[] = {17, 17, 30, 38};
    for (int i = 0; i < 4; ++i) {
        char html[1024];
        int n = snprintf(html, sizeof html,
                         "<div id=g style='display:grid;grid-template-rows:repeat(3,3px);"
                         "grid-template-columns:10px;row-gap:1px;align-content:start;background:red;%s'>"
                         "<div id=a style='background:blue'></div><div id=b style='background:blue'></div>"
                         "<div id=c style='background:blue'></div></div>",
                         styles[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100) &&
               !sb_view_set_zoom(v, 150));
        assert(fill(v, "g")->h == heights[i]);
        assert(fill(v, "a")->y == 0 && fill(v, "a")->h == 5);
        assert(fill(v, "b")->y == 6 && fill(v, "b")->h == 5);
        assert(fill(v, "c")->y == 12 && fill(v, "c")->h == 5);
        sb_view_destroy(v);
    }
}
int main(void) {
    const int pair[3][4] = {{0, 48, 72, 0}, {0, 71, 108, 0}, {0, 95, 144, 0}};
    const int repeat[3][4] = {{0, 2, 3, 5}, {0, 2, 5, 7}, {0, 3, 6, 9}};
    const int integer[3][4] = {{0, 1, 2, 3}, {0, 2, 3, 5}, {0, 2, 4, 6}};
    tracks("47.5px 24.5px", 0, 2, pair);
    tracks("minmax(47.5px,47.5px) minmax(24.5px,24.5px)", 0, 2, pair);
    tracks("47.5px 24.5px", 1, 2, pair);
    tracks("repeat(3,1.5px)", 0, 3, repeat);
    tracks("repeat(3,1px)", 0, 3, integer);
    auto_height_row_gap();
    puts("fractional grid track geometry passed");
    return 0;
}
