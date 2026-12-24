#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context; return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static const sb_command *fill(const sb_view *view, const char *id) {
    for (size_t n = 0; n < view->doc.count; ++n)
        if (!strcmp(view->doc.nodes[n].id, id))
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL)
                    return &view->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void two_rows(int reverse, int span, const char *rows, const char *sizing, int expected, int bottom) {
    const char *a = "<div id=a style='grid-row:1;grid-column:1;background:blue;height:40px'></div>";
    const char *b = "<div id=b style='grid-row:2;grid-column:1;background:green;height:60px'></div>";
    char middle[200], html[1536];
    snprintf(middle, sizeof middle, "<div id=s style='grid-row:1/3;grid-column:2;background:red;height:%dpx'></div>", span);
    snprintf(html, sizeof html,
             "<style>body{margin:0}#g{display:grid;width:20px;grid-template-columns:10px 10px;"
             "grid-template-rows:%s;row-gap:8px;background:#eee;%s}</style>"
             "<div id=g>%s%s%s</div>", rows, sizing, reverse ? middle : a, b, reverse ? a : middle);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        int height = fill(view, "g")->h, y = fill(view, "b")->y;
        if (height != expected * z || y != bottom * z)
            fprintf(stderr, "rows %s span %d reverse %d zoom %d got height %d bottom %d expected %d %d\n",
                    rows, span, reverse, z, height, y, expected * z, bottom * z);
        assert(height == expected * z && y == bottom * z);
    }
    sb_view_destroy(view);
}
/* Extracted geometry from grid-spanning-items-unspanned-track-growth-limit-001.html:
 * the 2-row item's 100px precedes the overlapping 3-row item's 300px. */
static void wpt_shape(int reverse) {
    const char *a = "<div id=a style='grid-row:1/3;grid-column:1;width:10px;height:100px;background:blue'></div>";
    const char *b = "<div id=b style='grid-row:2/5;grid-column:2;width:10px;height:300px;background:green'></div>";
    char html[1024];
    snprintf(html, sizeof html,
             "<style>body{margin:0}#g{display:grid;grid-template-columns:10px 10px;"
             "grid-template-rows:auto auto auto auto;width:100px;background:red}</style><div id=g>%s%s</div>",
             reverse ? b : a, reverse ? a : b);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        assert(fill(view, "g")->h == 350 * z && fill(view, "a")->y == 0 &&
               fill(view, "a")->h == 100 * z && fill(view, "b")->y == 50 * z && fill(view, "b")->h == 300 * z);
    }
    sb_view_destroy(view);
}
static void overlap(int reverse, int full) {
    const char *first = "<div style='grid-row:1/3;grid-column:2;height:84px'></div>";
    const char *second = "<div style='grid-row:2/4;grid-column:3;height:104px'></div>";
    char html[1536];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:40px;background:red;"
        "grid-template-columns:10px 10px 10px 10px;grid-template-rows:auto auto auto;row-gap:4px}"
        ".single{grid-column:1;height:20px;background:blue}</style>"
        "<div id=g><div style='grid-row:1/4;grid-column:4;height:%dpx'></div>%s"
        "<div id=a class=single style='grid-row:1'></div>"
        "<div id=b class=single style='grid-row:2'></div>"
        "<div id=c class=single style='grid-row:3'></div>%s</div>",
        full ? 178 : 0, reverse ? first : second, reverse ? second : first);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 400));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        assert(fill(view, "g")->h == (full ? 178 : 148) * z);
        assert(fill(view, "a")->y == 0 && fill(view, "b")->y == (full ? 54 : 44) * z &&
               fill(view, "c")->y == (full ? 118 : 98) * z);
    }
    sb_view_destroy(view);
}

static void mixed_rows(int reverse) {
    const char *first = "<div style='grid-row:1/3;grid-column:2;height:100px'></div>";
    const char *second = "<div style='grid-row:3/5;grid-column:3;height:110px'></div>";
    char html[2048];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:50px;background:red;"
        "grid-template-columns:10px 10px 10px 10px 10px;grid-template-rows:40px auto 30px auto;"
        "row-gap:8px}.mark{grid-column:5;background:blue}</style>"
        "<div id=g><div style='grid-row:2;grid-column:1;height:20px'></div>"
        "<div style='grid-row:4;grid-column:1;height:40px'></div>%s%s"
        "<div style='grid-row:2/5;grid-column:2;height:180px'></div>"
        "<div style='grid-row:1/5;grid-column:4;height:240px'></div>"
        "<div id=a class=mark style='grid-row:1'></div><div id=b class=mark style='grid-row:2'></div>"
        "<div id=c class=mark style='grid-row:3'></div><div id=d class=mark style='grid-row:4'></div></div>",
        reverse ? second : first, reverse ? first : second);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 400));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        assert(fill(view, "g")->h == 240 * z);
        assert(fill(view, "a")->y == 0 && fill(view, "a")->h == 40 * z);
        assert(fill(view, "b")->y == 48 * z && fill(view, "b")->h == 63 * z);
        assert(fill(view, "c")->y == 119 * z && fill(view, "c")->h == 30 * z);
        assert(fill(view, "d")->y == 157 * z && fill(view, "d")->h == 83 * z);
    }
    sb_view_destroy(view);
}

int main(void) {
    for (int reverse = 0; reverse < 2; ++reverse) {
        two_rows(reverse, 168, "auto auto", "", 168, 78);
        two_rows(reverse, 168, "auto auto", "height:120px", 120, 78);
        two_rows(reverse, 80, "auto auto", "", 108, 48);
        two_rows(reverse, 168, "40px 60px", "", 108, 48);
        two_rows(reverse, 168, "40px auto", "", 168, 48);
        two_rows(reverse, 168, "auto 60px", "", 168, 108);
        two_rows(reverse, 80, "40px auto", "", 108, 48);
        two_rows(reverse, 80, "auto 60px", "", 108, 48);
        two_rows(reverse, 168, "minmax(0px,40px) auto", "", 108, 48);
        two_rows(reverse, 168, "1fr auto", "", 108, 48);
        mixed_rows(reverse);
        overlap(reverse, 0);
        overlap(reverse, 1);
        wpt_shape(reverse);
    }
    puts("grid row spanning contributions passed"); return 0;
}
