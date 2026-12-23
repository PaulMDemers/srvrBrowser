#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Scalable Ahem-like metrics: every character, including a space, is one em. */
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx; return (sb_metrics){(int)strlen(text) * size, size, 0};
}
static sb_view *page(const char *html) {
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 1000));
    return view;
}
static const sb_command *fill(const sb_view *view, const char *id) {
    for (size_t n = 0; n < view->doc.count; ++n)
        if (!strcmp(view->doc.nodes[n].id, id))
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL)
                    return &view->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void single(void) {
    struct specimen { const char *grid, *child, *text; int gw, cw, ch; } cases[] = {
        {"width:max-content", "", "XXXXX XXXXXX", 120, 120, 10},
        {"width:max-content;max-width:100px", "", "XXXXX XXXXXX", 100, 100, 20},
        {"width:max-content;min-width:130px", "", "XXXXX XXXXXX", 130, 130, 10},
        {"width:min-content", "", "XXXXX XXXXXX", 60, 60, 20},
        {"width:min-content;min-width:100px", "", "XXXXX XXXXXX", 100, 100, 20},
        {"width:max-content", "width:100%", "XXXXX XXXXXX", 120, 120, 10},
        {"width:max-content;max-width:100px", "width:100%", "XXXXX XXXXXX", 100, 100, 20},
        {"width:max-content", "width:50%", "XXXXX XXXXXX", 120, 60, 20},
        {"width:max-content", "max-width:50%", "XXXXX XXXXXX", 120, 60, 20},
        {"width:max-content;max-width:100px", "max-width:100%", "XXXXX XXXXXX", 100, 100, 20},
        {"width:min-content", "white-space:nowrap", "XXXXX XXXXXX", 120, 120, 10},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<div style='font-size:10px;line-height:10px'><div id=g style='display:grid;%s;background:red'>"
            "<div id=c style='%s;background:blue'>%s</div></div></div>",
            cases[i].grid, cases[i].child, cases[i].text);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(view, zoom * 100));
            const sb_command *g = fill(view, "g"), *c = fill(view, "c");
            assert(g->w == cases[i].gw * zoom && c->w == cases[i].cw * zoom && c->h == cases[i].ch * zoom);
        }
        sb_view_destroy(view);
    }
}
static void multiple(void) {
    struct specimen { const char *constraint, *alignment, *first, *second; int gw, a, b; } cases[] = {
        {"max-width:140px", "start", "AA AAAA", "BB BBBBBB", 140, 55, 75},
        {"min-width:200px", "start", "AA AAAA", "BB BBBBBB", 200, 70, 90},
        {"min-width:200px", "stretch", "AA AAAA", "BB BBBBBB", 200, 85, 105},
        {"max-width:160px", "start", "A AAAA", "BBB BBBBBB", 160, 60, 90},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[1024]; int n = snprintf(html, sizeof html,
            "<div id=g style='display:grid;width:max-content;%s;grid-auto-flow:column;"
            "grid-template-rows:10px;column-gap:10px;justify-content:%s;"
            "font-size:10px;line-height:10px;background:red'>"
            "<div id=a style='background:blue'>%s</div>"
            "<div id=b style='background:green'>%s</div></div>",
            cases[i].constraint, cases[i].alignment, cases[i].first, cases[i].second);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(view, zoom * 100));
            const sb_command *g = fill(view,"g"), *a = fill(view,"a"), *b = fill(view,"b");
            assert(g->w == cases[i].gw * zoom && a->w == cases[i].a * zoom &&
                   b->x == (cases[i].a + 10) * zoom && b->w == cases[i].b * zoom);
        }
        sb_view_destroy(view);
    }
}
int main(void) { single(); multiple(); puts("grid intrinsic text geometry passed"); return 0; }
