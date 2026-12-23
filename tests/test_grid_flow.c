#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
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
static void explicit_order(void) {
    const char html[] = "<div style='display:grid;position:relative;width:64px;height:27px;"
        "grid-template-columns:10px 20px 30px;grid-template-rows:10px 15px;"
        "grid-auto-flow:column;gap:2px;align-content:start'>"
        "<div id=a style='background:red'></div><div style='display:none'></div>"
        "<div id=b style='background:blue'></div>"
        "<div style='position:absolute;left:60px;top:0;width:4px;height:4px;background:black'></div>"
        "<div id=c style='order:-1;background:green'></div>"
        "<div id=d style='background:purple'></div><div id=e style='background:yellow'></div>"
        "<div id=f style='background:orange'></div></div>";
    const char *ids[] = {"c", "a", "b", "d", "e", "f"};
    const int xs[] = {0, 0, 12, 12, 34, 34};
    const int ys[] = {0, 12, 0, 12, 0, 12};
    const int widths[] = {10, 10, 20, 20, 30, 30};
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        for (int i = 0; i < 6; ++i) {
            const sb_command *c = fill(view, ids[i]);
            assert(c->x == xs[i] * zoom && c->y == ys[i] * zoom &&
                   c->w == widths[i] * zoom && c->h == (i % 2 ? 15 : 10) * zoom);
        }
    }
    sb_view_destroy(view);
}
static void many_columns(void) {
    char html[2048];
    int n = snprintf(html, sizeof html,
        "<div style='display:grid;width:100px;height:10px;grid-auto-flow:column;"
        "grid-auto-columns:3px;column-gap:1px;justify-content:start'>");
    assert(n > 0); size_t used = (size_t)n;
    for (int i = 0; i < 10; ++i) {
        n = snprintf(html + used, sizeof html - used, "<div id=n%d style='background:red'></div>", i);
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    assert(used + sizeof "</div>" <= sizeof html); strcpy(html + used, "</div>");
    sb_view *view = page(html);
    for (int i = 0; i < 10; ++i) {
        char id[12]; snprintf(id, sizeof id, "n%d", i);
        const sb_command *c = fill(view, id);
        assert(c->x == 4 * i && c->w == 3 && c->y == 0 && c->h == 10);
    }
    sb_view_destroy(view);
}
static void percent_columns(void) {
    const char html[] = "<div style='display:grid;width:100px;height:10px;grid-auto-flow:column;"
        "grid-auto-columns:25%;gap:2px;justify-content:end'>"
        "<div id=a style='background:red'></div><div id=b style='background:blue'></div>"
        "<div id=c style='background:green'></div></div>";
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        assert(fill(view, "a")->x == 21 * zoom && fill(view, "a")->w == 25 * zoom &&
               fill(view, "b")->x == 48 * zoom && fill(view, "b")->w == 25 * zoom &&
               fill(view, "c")->x == 75 * zoom && fill(view, "c")->w == 25 * zoom);
    }
    sb_view_destroy(view);
}
static void intrinsic_and_fraction(void) {
    const char *templates[] = {"", "grid-template-columns:1fr;"};
    const int x[][3] = {{0, 34, 78}, {0, 78, 100}};
    const int widths[][2] = {{32, 42}, {76, 20}};
    for (int i = 0; i < 2; ++i) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<div style='display:grid;width:100px;height:50px;gap:2px;grid-auto-flow:column;%s'>"
            "<div id=a style='background:red'><div style='width:10px'></div></div>"
            "<div id=b style='background:blue'><div style='width:20px'></div></div>"
            "<div id=c style='background:green'></div></div>", templates[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        assert(fill(view, "a")->x == x[i][0] && fill(view, "a")->w == widths[i][0] &&
               fill(view, "b")->x == x[i][1] && fill(view, "b")->w == widths[i][1]);
        if (!i) assert(fill(view, "c")->x == x[i][2] && fill(view, "c")->w == 22);
        sb_view_destroy(view);
    }
    const char html[] = "<div style='display:grid;width:100px;height:10px;grid-auto-flow:column;"
        "grid-template-columns:1fr;grid-auto-columns:20px;column-gap:2px'>"
        "<div id=a style='background:red'></div><div id=b style='background:blue'></div>"
        "<div id=c style='background:green'></div></div>";
    sb_view *view = page(html);
    assert(fill(view, "a")->w == 56 && fill(view, "b")->x == 58 && fill(view, "b")->w == 20 &&
           fill(view, "c")->x == 80 && fill(view, "c")->w == 20);
    sb_view_destroy(view);
}
/* A later column increases the first intrinsic row. Both 1fr rows use the
 * largest contribution, and the following block starts below the whole grid. */
static void indefinite_fractional_rows(void) {
    const char html[] = "<div id=grid style='display:grid;width:40px;grid-auto-flow:column;"
        "grid-auto-columns:20px;grid-template-rows:1fr 1fr;row-gap:2px;background:#eee'>"
        "<div id=a style='background:red'><div style='height:5px'></div></div>"
        "<div id=b style='background:blue'><div style='height:5px'></div></div>"
        "<div id=c style='background:green'><div style='height:20px'></div></div>"
        "<div id=d style='background:purple'><div style='height:7px'></div></div></div>"
        "<div id=after style='height:4px;background:black'></div>";
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        assert(fill(view, "grid")->h == 42 * zoom && fill(view, "after")->y == 42 * zoom);
        assert(fill(view, "a")->x == 0 && fill(view, "a")->y == 0 &&
               fill(view, "a")->h == 20 * zoom);
        assert(fill(view, "b")->x == 0 && fill(view, "b")->y == 22 * zoom &&
               fill(view, "b")->h == 20 * zoom);
        assert(fill(view, "c")->x == 20 * zoom && fill(view, "c")->y == 0 &&
               fill(view, "c")->h == 20 * zoom);
        assert(fill(view, "d")->x == 20 * zoom && fill(view, "d")->y == 22 * zoom &&
               fill(view, "d")->h == 20 * zoom);
    }
    sb_view_destroy(view);
}

static void column_shorthand(void) {
    const char html[] = "<div style='display:grid;width:64px;height:27px;"
        "grid:10px 15px / auto-flow 20px;gap:2px;justify-content:start'>"
        "<div id=a style='background:red'></div><div id=b style='background:blue'></div>"
        "<div id=c style='background:green'></div><div id=d style='background:purple'></div>"
        "<div id=e style='background:yellow'></div><div id=f style='background:orange'></div></div>";
    const char *ids[] = {"a", "b", "c", "d", "e", "f"};
    sb_view *view = page(html);
    for (int i = 0; i < 6; ++i) {
        const sb_command *item = fill(view, ids[i]);
        assert(item->x == (i / 2) * 22 && item->y == (i % 2) * 12 &&
               item->w == 20 && item->h == (i % 2 ? 15 : 10));
    }
    sb_view_destroy(view);
}

static void repeating_implicit_columns(void) {
    const char html[] = "<div style='display:grid;width:100px;height:10px;grid-auto-flow:column;"
        "grid-template-columns:10px 15px;grid-auto-columns:25% 5px 0;column-gap:1px;"
        "justify-content:start'>"
        "<div id=a style='background:red'></div><div id=b style='background:red'></div>"
        "<div id=c style='background:red'></div><div id=d style='background:red'></div>"
        "<div></div><div id=e style='background:red'></div><div id=f style='background:red'></div>"
        "<div></div><div id=g style='background:red'></div></div>";
    const char *ids[] = {"a", "b", "c", "d", "e", "f", "g"};
    const int x[] = {0, 11, 27, 53, 60, 86, 93};
    const int width[] = {10, 15, 25, 5, 25, 5, 25};
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        for (int i = 0; i < 7; ++i) {
            const sb_command *item = fill(view, ids[i]);
            assert(item->x == x[i] * zoom && item->w == width[i] * zoom);
        }
    }
    sb_view_destroy(view);
}

/* Chrome's subpixel track sizes make the third end 44px, below the 44.5px
 * that results from treating each percentage as an exact real number. */
static void fractional_percent_edge(void) {
    const char html[] = "<div style='display:grid;width:89px;height:10px;grid-auto-flow:column;"
        "grid-template-columns:10% 25%;grid-auto-columns:15%;justify-content:start'>"
        "<div id=a style='background:red'></div><div id=b style='background:blue'></div>"
        "<div id=c style='background:green'></div></div>";
    sb_view *view = page(html);
    assert(fill(view, "a")->x == 0 && fill(view, "a")->w == 9 &&
           fill(view, "b")->x == 9 && fill(view, "b")->w == 22 &&
           fill(view, "c")->x == 31 && fill(view, "c")->x + fill(view, "c")->w == 44);
    sb_view_destroy(view);
}

static void implicit_overflow_rollback(void) {
    const char html[] = "<style>.grid{display:grid;width:100px;height:10px;"
        "grid-auto-flow:column;grid-auto-columns:10px;justify-content:start}"
        "@media(min-width:200px){.grid{grid-auto-columns:10000px}}</style>"
        "<div class=grid><div></div><div></div><div></div><div></div><div></div>"
        "<div></div><div></div><div></div><div></div>"
        "<div id=last style='min-width:0;background:red'>"
        "<div style='width:1000%'><div style='width:1000%'><div style='width:1000%'>"
        "<div style='width:1000%'><div style='width:1000%'><div style='width:1000%'>"
        "Keep</div></div></div></div></div></div></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 160));
    assert(fill(view, "last")->x == 90 && fill(view, "last")->w == 10 &&
           strstr(sb_view_text(view), "Keep"));
    size_t start = (size_t)(strstr(sb_view_text(view), "Keep") - sb_view_text(view));
    assert(!sb_view_select(view, start, start + 4));
    sb_command *commands = view->layout.commands;
    size_t count = view->layout.count, used = view->used;
    uint64_t generation = view->parses;
    assert(sb_view_layout(view, 220) == -1);
    assert(view->layout.commands == commands && view->layout.count == count &&
           view->layout.width == 160 && view->used == used && view->parses == generation &&
           fill(view, "last")->x == 90 && fill(view, "last")->w == 10 &&
           strstr(sb_view_text(view), "Keep"));
    size_t selected = 0;
    assert(sb_view_selection(view, &selected) && selected == 4);
    sb_view_destroy(view);
}

int main(void) {
    explicit_order(); many_columns(); percent_columns(); intrinsic_and_fraction();
    indefinite_fractional_rows(); column_shorthand(); repeating_implicit_columns();
    fractional_percent_edge(); implicit_overflow_rollback();
    return 0;
}
