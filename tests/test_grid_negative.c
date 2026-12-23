#include "core/internal.h"
#include <assert.h>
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
    assert(!"missing fill"); return NULL;
}
static void box(const sb_view *view, const char *id, int x, int y, int w, int h) {
    const sb_command *c = fill(view, id);
    assert(c->x == x && c->y == y && c->w == w && c->h == h);
}
static void signed_lines_and_patterns(void) {
    const char html[] = "<div style='display:grid;width:100px;height:80px;"
        "grid-template-columns:20px 20px 20px;grid-template-rows:10px 10px;"
        "grid-auto-columns:4px 6px;grid-auto-rows:3px 5px;gap:2px;"
        "justify-content:start;align-content:start'>"
        "<div id=a style='grid-column:-6 / -4;grid-row:-4 / -3;background:red'></div>"
        "<div id=b style='grid-column:auto / 1;grid-row:1 / 2;background:blue'></div>"
        "<div id=c style='grid-column:span 2 / 2;grid-row:2 / 3;background:green'></div>"
        "<div id=d style='grid-column:-2 / 2;grid-row:1 / 2;background:purple'></div>"
        "<div id=e style='grid-area:-2 / -2 / -1 / -1;background:orange'></div>"
        "<div id=f style='grid-column:4 / 6;grid-row:3 / 5;background:yellow'></div></div>";
    sb_view *view = page(html);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        box(view, "a", 0, 0, 12*z, 5*z);
        box(view, "b", 6*z, 7*z, 6*z, 10*z);
        box(view, "c", 6*z, 19*z, 28*z, 10*z);
        box(view, "d", 36*z, 7*z, 20*z, 10*z);
        box(view, "e", 58*z, 19*z, 20*z, 10*z);
        box(view, "f", 80*z, 31*z, 12*z, 10*z);
    }
    sb_view_destroy(view);
}
static void percentage_and_fraction(void) {
    const char html[] = "<div style='display:grid;width:100px;height:10px;"
        "grid-template-columns:minmax(10px,1fr) 20px;grid-template-rows:10px;"
        "grid-auto-columns:5% 6px;column-gap:2px;justify-content:start'>"
        "<div id=pre style='grid-column:-5 / -3;grid-row:1 / 2;background:red'></div>"
        "<div id=main style='grid-column:1 / 2;grid-row:1 / 2;background:blue'></div>"
        "<div id=post style='grid-column:3 / 5;grid-row:1 / 2;background:green'></div></div>";
    sb_view *view = page(html);
    box(view, "pre", 0, 0, 13, 10);
    box(view, "main", 15, 0, 48, 10);
    box(view, "post", 87, 0, 13, 10);
    sb_view_destroy(view);
}
static void extreme_negative(void) {
    const char html[] = "<div style='display:grid;width:100px;height:10px;"
        "grid-template-columns:1px;grid-template-rows:10px;grid-auto-columns:1px;"
        "justify-content:start'><div id=a style='grid-column:-2147483647 / -2147483646;"
        "grid-row:1 / 2;background:red'></div></div>";
    sb_view *view = page(html);
    box(view, "a", 0, 0, 1, 10);
    sb_view_destroy(view);
}
/* The first phase places row-locked items in order-modified source order.
 * Their shared third column is implicit; automatic items then use holes. */
static void row_locked_items(void) {
    const char html[] = "<div style='display:grid;width:50px;height:40px;"
        "grid-template-columns:10px 10px;grid-template-rows:10px 10px;"
        "grid-auto-columns:10px;grid-auto-rows:4px 6px;gap:2px;"
        "justify-content:start;align-content:start'>"
        "<div id=a style='grid-row:1 / 2;background:red'></div>"
        "<div id=b style='grid-row:1 / 2;order:-1;background:blue'></div>"
        "<div id=c style='grid-row:-4 / -3;background:green'></div>"
        "<div id=d style='grid-row:2 / 3;background:purple'></div>"
        "<div id=j style='grid-row:1 / 2;background:orange'></div>"
        "<div id=e style='grid-row:auto / span 1;grid-column:auto / span 1;background:red'></div>"
        "<div id=f style='background:blue'></div>"
        "<div id=g style='background:green'></div><div id=h style='background:purple'></div>"
        "</div>";
    sb_view *view = page(html);
    box(view, "b", 0, 8, 10, 10); box(view, "a", 12, 8, 10, 10);
    box(view, "j", 24, 8, 10, 10); box(view, "c", 0, 0, 10, 6);
    box(view, "d", 0, 20, 10, 10); box(view, "e", 12, 0, 10, 6);
    box(view, "f", 24, 0, 10, 6); box(view, "g", 12, 20, 10, 10);
    box(view, "h", 24, 20, 10, 10);
    sb_view_destroy(view);
}

static void column_locked_items(void) {
    const char html[] = "<div style='display:grid;width:40px;height:50px;grid-auto-flow:column;"
        "grid-template-columns:10px 10px;grid-template-rows:10px 10px;"
        "grid-auto-columns:4px 6px;grid-auto-rows:10px;gap:2px;"
        "justify-content:start;align-content:start'>"
        "<div id=a style='grid-column:1 / 2;background:red'></div>"
        "<div id=b style='grid-column:1 / 2;order:-1;background:blue'></div>"
        "<div id=c style='grid-column:-4 / -3;background:green'></div>"
        "<div id=d style='grid-column:2 / 3;background:purple'></div>"
        "<div id=j style='grid-column:1 / 2;background:orange'></div>"
        "<div id=e style='grid-row:auto / span 1;grid-column:auto / span 1;background:red'></div>"
        "<div id=f style='background:blue'></div>"
        "<div id=g style='background:green'></div><div id=h style='background:purple'></div>"
        "</div>";
    sb_view *view = page(html);
    box(view, "b", 8, 0, 10, 10); box(view, "a", 8, 12, 10, 10);
    box(view, "j", 8, 24, 10, 10); box(view, "c", 0, 0, 6, 10);
    box(view, "d", 20, 0, 10, 10); box(view, "e", 0, 12, 6, 10);
    box(view, "f", 0, 24, 6, 10); box(view, "g", 20, 12, 10, 10);
    box(view, "h", 20, 24, 10, 10);
    sb_view_destroy(view);
}

static void automatic_spans_without_templates(void) {
    const char html[] = "<div style='display:grid;width:30px;height:30px;"
        "grid-auto-columns:10px;grid-auto-rows:10px;"
        "justify-content:start;align-content:start'>"
        "<div id=a style='grid-row:auto / span 1;grid-column:auto / span 1;background:red'></div>"
        "<div id=b style='grid-row:auto / span 1;grid-column:auto / span 1;background:blue'></div>"
        "<div id=c style='grid-row:auto / span 1;grid-column:auto / span 1;background:green'></div>"
        "</div>";
    sb_view *view = page(html);
    box(view, "a", 0, 0, 10, 10);
    box(view, "b", 0, 10, 10, 10);
    box(view, "c", 0, 20, 10, 10);
    sb_view_destroy(view);
}

int main(void) {
    signed_lines_and_patterns(); percentage_and_fraction(); extreme_negative();
    row_locked_items(); column_locked_items(); automatic_spans_without_templates();
    return 0;
}
