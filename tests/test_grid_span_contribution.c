#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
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

static void check(int width, int reverse, const char *tracks, int gap,
                  int expected, int second, int second_zoom) {
    const char *a = "<div style='grid-row:1;grid-column:1;width:40px'></div>";
    const char *b = "<div style='grid-row:1;grid-column:2;width:60px'></div>";
    char span[160], html[2048];
    snprintf(span, sizeof span, "<div style='grid-row:2;grid-column:1 / 3;width:%dpx'></div>", width);
    snprintf(html, sizeof html,
             "<style>body{margin:0}.grid{display:grid;width:max-content;grid-template-columns:%s;"
             "grid-template-rows:10px 10px 10px;column-gap:%dpx;background:#eee}</style>"
             "<div id=g class=grid>%s%s%s"
             "<div id=l style='grid-row:3;grid-column:1;background:red'></div>"
             "<div id=r style='grid-row:3;grid-column:2;background:blue'></div></div>",
             tracks, gap, reverse ? span : a, b, reverse ? a : span);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        int got = fill(view, "g")->w, position = fill(view, "r")->x;
        int expected_position = zoom == 1 ? second : second_zoom;
        if (got != expected * zoom || position != expected_position)
            fprintf(stderr, "span %d, tracks %s, gap %d, reverse %d, zoom %d: "
                    "width %d expected %d, second %d expected %d\n",
                    width, tracks, gap, reverse, zoom, got, expected * zoom, position, expected_position);
        assert(got == expected * zoom && position == expected_position);
    }
    sb_view_destroy(view);
}

static void mixed_text(const char *sizing, int span, int expected, int first) {
    char html[1536];
    snprintf(html, sizeof html,
             "<style>body{margin:0}.grid{display:grid;width:%s;"
             "grid-template-columns:auto auto;grid-template-rows:10px 10px 10px;background:red}"
             "</style><div id=g class=grid>"
             "<div style='grid-row:1;grid-column:1'>aa aa aa aa aa</div>"
             "<div style='grid-row:1;grid-column:2;width:20px'></div>"
             "<div style='grid-row:2;grid-column:1 / 3;width:%dpx'></div>"
             "<div id=l style='grid-row:3;grid-column:1;background:red'></div>"
             "<div id=r style='grid-row:3;grid-column:2;background:blue'></div></div>",
             sizing, span);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    /* First track min/max 10/70, second 20/20. The span grows the
     * first track to its limit, then grows both beyond their limits. */
    assert(fill(view, "g")->w == expected && fill(view, "r")->x == first);
    sb_view_destroy(view);
}

static void empty_track(const char *sizing, int expected, int first) {
    char html[1024];
    snprintf(html, sizeof html,
             "<style>body{margin:0}.grid{display:grid;width:%s;grid-template-columns:auto auto;"
             "grid-template-rows:10px 10px;background:red}</style>"
             "<div id=g class=grid><div id=a style='grid-row:1;grid-column:1;background:red'>"
             "aa aa aa aa aa</div><div style='grid-row:2;grid-column:1 / 3;width:100px'></div></div>",
             sizing);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    assert(fill(view, "g")->w == expected && fill(view, "a")->w == first);
    sb_view_destroy(view);
}

static void many_auto_columns(void) {
    const char html[] =
        "<style>body{margin:0}</style><div id=g style='display:grid;width:max-content;"
        "grid-auto-flow:column;grid-template-rows:10px;background:red'>"
        "<div style='width:10px'></div><div style='width:10px'></div>"
        "<div style='width:10px'></div><div style='width:10px'></div>"
        "<div style='width:10px'></div><div style='width:10px'></div>"
        "<div style='width:10px'></div><div style='width:10px'></div>"
        "<div style='width:10px'></div><div id=last style='width:10px;background:blue'></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    assert(fill(view, "g")->w == 100 && fill(view, "last")->x == 90);
    sb_view_destroy(view);
}

/* Two neighboring spans compete for the middle track. Use the larger
 * increase there, then distribute any deficit from the three-track span. */
static void overlap(int reverse, int full) {
    const char *left = "<div style='grid-row:2;grid-column:1/3;width:84px'></div>";
    const char *right = "<div style='grid-row:3;grid-column:2/4;width:104px'></div>";
    char html[1536];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;background:red;"
        "grid-template-columns:auto auto auto;grid-template-rows:10px 10px 10px 10px;"
        "column-gap:4px}.single{grid-row:1;width:20px;background:blue}</style>"
        "<div id=g><div style='grid-row:4;grid-column:1/4;width:%dpx'></div>"
        "%s<div class=single id=a style='grid-column:1'></div>"
        "<div class=single id=b style='grid-column:2'></div>"
        "<div class=single id=c style='grid-column:3'></div>%s</div>",
        full ? 178 : 0, reverse ? left : right, reverse ? right : left);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 400));
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        assert(fill(view, "g")->w == (full ? 178 : 148) * zoom);
        assert(fill(view, "a")->x == 0);
        assert(fill(view, "b")->x == (full ? 54 : 44) * zoom);
        assert(fill(view, "c")->x == (full ? 118 : 98) * zoom);
    }
    sb_view_destroy(view);
}

/* Chrome: 40px/auto/30px/auto, with two short spans followed by
 * longer overlapping spans, resolves to 40/63/30/83px and 240px total. */
static void mixed_tracks(int reverse, const char *sizing) {
    const char *left = "<div style='grid-row:2;grid-column:1/3;width:100px'></div>";
    const char *right = "<div style='grid-row:2;grid-column:3/5;width:110px'></div>";
    char html[2048];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:%s;background:red;"
        "grid-template-columns:40px auto 30px auto;grid-template-rows:10px 10px 10px 10px 10px;"
        "column-gap:8px}.mark{grid-row:5;background:blue}</style>"
        "<div id=g><div style='grid-row:1;grid-column:2;width:20px'></div>"
        "<div style='grid-row:1;grid-column:4;width:40px'></div>"
        "%s%s<div style='grid-row:3;grid-column:2/5;width:180px'></div>"
        "<div style='grid-row:4;grid-column:1/5;width:240px'></div>"
        "<div id=a class=mark style='grid-column:1'></div>"
        "<div id=b class=mark style='grid-column:2'></div>"
        "<div id=c class=mark style='grid-column:3'></div>"
        "<div id=d class=mark style='grid-column:4'></div></div>",
        sizing, reverse ? right : left, reverse ? left : right);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 400));
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        assert(fill(view, "g")->w == 240 * zoom);
        assert(fill(view, "a")->x == 0 && fill(view, "a")->w == 40 * zoom);
        assert(fill(view, "b")->x == 48 * zoom && fill(view, "b")->w == 63 * zoom);
        assert(fill(view, "c")->x == 119 * zoom && fill(view, "c")->w == 30 * zoom);
        assert(fill(view, "d")->x == 157 * zoom && fill(view, "d")->w == 83 * zoom);
    }
    sb_view_destroy(view);
}

int main(void) {
    mixed_text("max-content", 90, 90, 70);
    mixed_text("max-content", 100, 100, 75);
    mixed_text("max-content", 108, 108, 79);
    mixed_text("max-content", 140, 140, 95);
    mixed_text("min-content", 100, 100, 75);
    empty_track("min-content", 100, 55);
    empty_track("max-content", 115, 70);
    many_auto_columns();
    for (int reverse = 0; reverse < 2; ++reverse) {
        mixed_tracks(reverse, "max-content");
        mixed_tracks(reverse, "min-content");
        check(168, reverse, "40px auto", 8, 168, 48, 96);
        check(168, reverse, "auto 40px", 8, 168, 128, 256);
        overlap(reverse, 0);
        overlap(reverse, 1);
        check(168, reverse, "auto auto", 8, 168, 78, 156);
        check(208, reverse, "auto auto", 8, 208, 98, 196);
        check(80, reverse, "auto auto", 8, 108, 48, 96);
        check(101, reverse, "auto auto", 0, 101, 41, 81);
        check(168, reverse, "40px 60px", 8, 108, 48, 96);
        check(168, reverse, "40px minmax(0px,60px)", 8, 108, 48, 96);
    }
    puts("grid spanning contributions passed");
    return 0;
}
