#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size / 2, size, 0};
}
static sb_view *page(const char *html) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 300));
    return v;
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
static void automatic_rows_and_columns(void) {
    for (int column = 0; column < 2; ++column)
        for (int stretch = 0; stretch < 2; ++stretch) {
            char html[1024];
            int n = snprintf(
                html, sizeof html,
                "<div style='display:grid;width:140px;grid-template-columns:repeat(2,auto);"
                "grid-template-rows:10px 10px;column-gap:10px;grid-auto-flow:%s;justify-content:%s'>"
                "<div id=a style='background:red'><div style='width:20px;height:10px'></div></div>"
                "<div id=b style='background:blue'><div style='width:%dpx;height:10px'></div></div>"
                "<div id=c style='background:green'><div style='width:%dpx;height:10px'></div></div>"
                "<div id=d style='background:yellow'><div style='width:50px;height:10px'></div></div></div>",
                column ? "column" : "row", stretch ? "stretch" : "start", column ? 30 : 40, column ? 40 : 30);
            assert(n > 0 && (size_t)n < sizeof html);
            sb_view *v = page(html);
            for (int z = 1; z <= 2; ++z) {
                assert(!sb_view_set_zoom(v, z * 100));
                const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c"), *d = fill(v, "d");
                int first = stretch ? 55 : 30, second = stretch ? 75 : 50;
                assert(a->x == 0 && a->w == first * z && d->x == (first + 10) * z && d->w == second * z);
                assert(b->x == (column ? 0 : first + 10) * z && b->w == (column ? first : second) * z);
                assert(c->x == (column ? first + 10 : 0) * z && c->w == (column ? second : first) * z);
            }
            sb_view_destroy(v);
        }
}
static void mixed_tracks(void) {
    const char html[] = "<div style='display:grid;width:140px;grid-template-columns:20px auto 1fr;"
                        "grid-template-rows:10px;column-gap:10px;justify-content:start'>"
                        "<div id=a style='background:red'></div><div id=b style='background:blue'><div "
                        "style='width:40px'></div></div>"
                        "<div id=c style='background:green'></div></div>";
    sb_view *v = page(html);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        assert(fill(v, "a")->w == 20 * z && fill(v, "b")->x == 30 * z && fill(v, "b")->w == 40 * z &&
               fill(v, "c")->x == 80 * z && fill(v, "c")->w == 60 * z);
    }
    sb_view_destroy(v);
}
static void leading_implicit(void) {
    const char html[] =
        "<div style='display:grid;width:100px;grid-template-columns:auto 20px;"
        "grid-template-rows:10px;grid-auto-columns:10px;column-gap:2px;justify-content:start'>"
        "<div id=a style='grid-column:-4 / -3;grid-row:1 / 2;background:red'></div>"
        "<div id=b style='grid-column:1 / 2;grid-row:1 / 2;background:blue'><div "
        "style='width:30px'></div></div>"
        "<div id=c style='grid-column:2 / 3;grid-row:1 / 2;background:green'></div></div>";
    sb_view *v = page(html);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        assert(fill(v, "a")->x == 0 && fill(v, "a")->w == 10 * z && fill(v, "b")->x == 12 * z &&
               fill(v, "b")->w == 30 * z && fill(v, "c")->x == 44 * z && fill(v, "c")->w == 20 * z);
    }
    sb_view_destroy(v);
}
static void unequal_text(void) {
    const char html[] = "<div id=g style='display:grid;width:min-content;grid-template-columns:auto auto;"
                        "grid-template-rows:10px;gap:2px;font-size:10px;line-height:10px;background:red'>"
                        "<div id=a style='background:blue'>aa bbbb</div><div id=b "
                        "style='background:green'>aaaaaa bb</div></div>";
    sb_view *v = page(html);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        assert(fill(v, "g")->w == 52 * z && fill(v, "a")->w == 20 * z && fill(v, "b")->x == 22 * z &&
               fill(v, "b")->w == 30 * z);
    }
    sb_view_destroy(v);
}
static void explicit_and_implicit_stretch(void) {
    const char html[] = "<div style='display:grid;width:100px;grid-template-columns:auto;"
                        "grid-template-rows:10px;grid-auto-columns:auto;justify-content:stretch'>"
                        "<div id=a style='grid-column:1 / 2;grid-row:1 / 2;background:red'><div "
                        "style='width:20px'></div></div>"
                        "<div id=b style='grid-column:2 / 3;grid-row:1 / 2;background:blue'><div "
                        "style='width:40px'></div></div></div>";
    sb_view *v = page(html);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        assert(fill(v, "a")->w == 40 * z && fill(v, "b")->x == 40 * z && fill(v, "b")->w == 60 * z);
    }
    sb_view_destroy(v);
}
int main(void) {
    automatic_rows_and_columns();
    mixed_tracks();
    leading_implicit();
    unequal_text();
    explicit_and_implicit_stretch();
    puts("explicit auto columns geometry passed");
    return 0;
}
