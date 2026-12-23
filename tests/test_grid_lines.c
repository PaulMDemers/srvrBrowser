#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *page(const char *html) {
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    return view;
}
static const sb_command *fill(const sb_view *view, const char *id) {
    for (size_t n = 0; n < view->doc.count; ++n)
        if (!strcmp(view->doc.nodes[n].id, id))
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL)
                    return &view->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void box(const sb_view *view, const char *id, int x, int y, int w, int h) {
    const sb_command *c = fill(view, id);
    assert(c->x == x && c->y == y && c->w == w && c->h == h);
}
static void spans(void) {
    const char html[] = "<div style='display:grid;width:100px;height:70px;"
        "grid-template-columns:10px 20px 30px;grid-template-rows:10px 15px 20px;"
        "grid-auto-columns:5px;gap:3px 2px;justify-content:start;align-content:start'>"
        "<div id=a style='grid-column:1 / 3;grid-row:1 / 3;background:red'>"
        "<div id=child style='width:50%;height:50%;background:black'></div></div>"
        "<div id=b style='grid-column:3 / span 2;grid-row:2 / span 2;background:blue'></div>"
        "<div id=c style='grid-column:span 2 / 4;grid-row:span 2 / 4;background:green'></div>"
        "<div id=d style='grid-column:3 / 1;grid-row-start:3;grid-row-end:2;background:purple'></div>"
        "<div id=e style='grid-column:2 / 2;grid-row:1 / 1;background:orange'></div>"
        "<div id=f style='grid-column:1;grid-row:3;background:yellow'></div></div>";
    sb_view *view = page(html);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, 100 * z));
        box(view, "a", 0, 0, 32*z, 28*z);
        box(view, "child", 0, 0, 16*z, 14*z);
        box(view, "b", 34*z, 13*z, 37*z, 38*z);
        box(view, "c", 12*z, 13*z, 52*z, 38*z);
        box(view, "d", 0, 13*z, 32*z, 15*z);
        box(view, "e", 12*z, 0, 20*z, 10*z);
        box(view, "f", 0, 31*z, 10*z, 20*z);
    }
    sb_view_destroy(view);
}
static void percent_and_fraction(void) {
    const char html[] = "<div style='display:grid;width:100px;height:50px;"
        "grid-template-columns:20% 1fr 20px;grid-template-rows:1fr 20%;gap:0'>"
        "<div id=a style='grid-column:2 / 4;grid-row:1 / 3;background:red'></div>"
        "<div id=b style='grid-column-start:1;grid-column-end:2;"
        "grid-row-start:2;grid-row-end:3;background:blue'></div></div>";
    sb_view *view = page(html);
    box(view, "a", 20, 0, 80, 50); box(view, "b", 0, 40, 20, 10);
    sb_view_destroy(view);
}
static void trailing_implicit(void) {
    const char html[] = "<div style='display:grid;width:100px;height:10px;"
        "grid-template-columns:10px;grid-template-rows:10px;grid-auto-columns:4px 6px;"
        "column-gap:1px;justify-content:start'>"
        "<div id=a style='grid-column:10 / 12;grid-row:1 / 2;background:red'></div>"
        "<div id=b style='grid-column:2 / 4;grid-row:1 / 2;background:blue'></div></div>";
    sb_view *view = page(html);
    box(view, "a", 59, 0, 11, 10);
    box(view, "b", 11, 0, 11, 10);
    sb_view_destroy(view);
}
/* An area spanning tracks includes the intervening distributed space. */
static void area_and_distribution(void) {
    const char html[] = "<div style='display:grid;width:100px;height:80px;"
        "grid-template-columns:10px 20px 10px;grid-template-rows:10px 20px 10px;"
        "justify-content:space-between;align-content:space-between'>"
        "<div id=a style='grid-area:1 / 1 / 3 / 3;background:red'></div>"
        "<div id=b style='grid-area:2 / 2 / 4 / 4;background:blue'></div>"
        "<div id=c style='grid-column:auto / 3;grid-row:auto / 3;background:green'></div>"
        "</div>";
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        box(view, "a", 0, 0, 60 * zoom, 50 * zoom);
        box(view, "b", 40 * zoom, 30 * zoom, 60 * zoom, 50 * zoom);
        box(view, "c", 40 * zoom, 30 * zoom, 20 * zoom, 20 * zoom);
    }
    sb_view_destroy(view);
}

/* Explicit placement creates all intervening implicit rows even without
 * items in them, and their heights contribute to following normal flow. */
static void trailing_implicit_rows(void) {
    const char html[] = "<div id=grid style='display:grid;width:10px;"
        "grid-template-columns:10px;grid-template-rows:10px;grid-auto-rows:4px 6px;"
        "row-gap:1px;background:#eee'>"
        "<div id=a style='grid-row:10 / 12;grid-column:1 / 2;background:red'></div>"
        "</div><div id=after style='height:4px;background:blue'></div>";
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        box(view, "grid", 0, 0, 10 * zoom, 70 * zoom);
        box(view, "a", 0, 59 * zoom, 10 * zoom, 11 * zoom);
        assert(fill(view, "after")->y == 70 * zoom && fill(view, "after")->h == 4 * zoom);
    }
    sb_view_destroy(view);
}

/* Grid 1 limits the supported implicit grid; an extreme line and span
 * are clamped to the final track rather than allocating billions of tracks. */
static void extreme_line_clamp(void) {
    const char html[] = "<div style='display:grid;width:100px;height:10px;"
        "grid-template-columns:1px;grid-template-rows:10px;grid-auto-columns:1px;"
        "justify-content:start'><div id=a style='grid-column:2147483647 / span 3;"
        "grid-row:1 / 2;background:red'></div></div>";
    sb_view *view = page(html);
    box(view, "a", 9999, 0, 1, 10);
    sb_view_destroy(view);
}

static void failed_reflow(void) {
    const char html[] = "<style>.grid{display:grid;width:100px;height:10px;"
        "grid-template-columns:10px;grid-template-rows:10px;grid-auto-columns:10px}"
        "@media(min-width:200px){.grid{grid-auto-columns:10000px}}</style>"
        "<div class=grid><div id=last style='grid-column:10 / 11;grid-row:1 / 2;"
        "min-width:0;background:red'><div style='width:1000%'><div style='width:1000%'>"
        "<div style='width:1000%'><div style='width:1000%'><div style='width:1000%'>"
        "<div style='width:1000%'>Keep</div></div></div></div></div></div></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 160));
    box(view, "last", 90, 0, 10, 10);
    assert(strstr(sb_view_text(view), "Keep"));
    size_t start = (size_t)(strstr(sb_view_text(view), "Keep") - sb_view_text(view));
    assert(!sb_view_select(view, start, start + 4));
    sb_command *commands = view->layout.commands;
    size_t count = view->layout.count, used = view->used;
    uint64_t generation = view->parses;
    assert(sb_view_layout(view, 220) == -1);
    assert(view->layout.commands == commands && view->layout.count == count &&
           view->layout.width == 160 && view->used == used && view->parses == generation &&
           strstr(sb_view_text(view), "Keep"));
    box(view, "last", 90, 0, 10, 10);
    size_t selected = 0;
    assert(sb_view_selection(view, &selected) && selected == 4);
    sb_view_destroy(view);
}
int main(void) {
    spans(); percent_and_fraction(); trailing_implicit(); area_and_distribution();
    trailing_implicit_rows(); extreme_line_clamp(); failed_reflow();
    return 0;
}
