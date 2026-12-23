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
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 160));
    return view;
}
static const sb_command *fill(const sb_view *view, const char *id) {
    for (size_t n = 0; n < view->doc.count; ++n)
        if (!strcmp(view->doc.nodes[n].id, id))
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL &&
                    view->layout.commands[i].color == 0xaa0000) return &view->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void pair(const char *a, const char *b, int extent, int first, int second, int wrap) {
    for (int column = 0; column < 2; ++column) for (int reverse = 0; reverse < 2; ++reverse) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<div style='display:flex;flex-direction:%s%s;flex-wrap:%s;align-content:start;"
            "width:%dpx;height:%dpx'><div id=a style='%s;%s:10px;background:#aa0000'></div>"
            "<div id=b style='%s;%s:10px;background:#aa0000'></div></div>",
            column ? "column" : "row", reverse ? "-reverse" : "", wrap ? "wrap" : "nowrap",
            column ? (wrap ? 20 : 10) : extent, column ? extent : (wrap ? 20 : 10),
            a, column ? "width" : "height", b, column ? "width" : "height");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(view, zoom * 100));
            const sb_command *ra = fill(view,"a"), *rb = fill(view,"b");
            int ma = column ? ra->y : ra->x, mb = column ? rb->y : rb->x;
            int sa = column ? ra->h : ra->w, sb = column ? rb->h : rb->w;
            int ca = column ? ra->x : ra->y, cb = column ? rb->x : rb->y;
            assert(ma == (reverse ? extent-first : 0)*zoom && sa == first*zoom);
            assert(mb == (wrap ? (reverse ? extent-second : 0) :
                          (reverse ? extent-first-second : first))*zoom && sb == second*zoom);
            assert(ca == 0 && cb == (wrap ? 10*zoom : 0));
        }
        sb_view_destroy(view);
    }
}
static void fractional_distribution(void) {
    /* Sum below one leaves unused space (or unresolved overflow). */
    pair("flex:.25 1 0px", "flex:.25 1 0px", 100,25,25,0);
    pair("flex:.25 1 0px", "flex:.75 1 0px", 100,25,75,0);
    pair("flex:.5 1 0px", "flex:1.5 1 0px", 100,25,75,0);
    pair("flex:0 .25 80px;min-width:0;min-height:0", "flex:0 .25 80px;min-width:0;min-height:0",
         100,65,65,0);
    /* Equal factors have unequal scaled shrink weights because bases differ. */
    pair("flex:0 .5 80px;min-width:0;min-height:0", "flex:0 .5 40px;min-width:0;min-height:0",
         90,60,30,0);
    pair("flex:0 .25 80px;min-width:0;min-height:0", "flex:0 .25 40px;min-width:0;min-height:0",
         90,70,35,0);
    pair("flex:.25 1 60px", "flex:.25 1 60px", 100,70,70,1);
}
static void freezing(void) {
    for (int column = 0; column < 2; ++column) {
        char first[128];
        int n = snprintf(first, sizeof first, "flex:1 1 8px;max-%s:12px", column ? "height" : "width");
        assert(n > 0 && (size_t)n < sizeof first);
        char html[768];
        n = snprintf(html, sizeof html, "<div style='display:flex;flex-direction:%s;width:%dpx;height:%dpx'>"
            "<div id=a style='%s;background:#aa0000'></div>"
            "<div id=b style='flex:.25 1 8px;background:#aa0000'></div></div>",
            column ? "column" : "row", column ? 10 : 80, column ? 80 : 10, first);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        assert((column ? fill(view,"a")->h : fill(view,"a")->w) == 12 &&
               (column ? fill(view,"b")->h : fill(view,"b")->w) == 24 &&
               (column ? fill(view,"b")->y : fill(view,"b")->x) == 12);
        sb_view_destroy(view);
        n = snprintf(html, sizeof html, "<div style='display:flex;flex-direction:%s;width:%dpx;height:%dpx'>"
            "<div id=a style='flex:0 1 48px;min-%s:46px;background:#aa0000'></div>"
            "<div id=b style='flex:0 .25 48px;min-%s:0;background:#aa0000'></div></div>",
            column ? "column" : "row", column ? 10 : 80, column ? 80 : 10,
            column ? "height" : "width", column ? "height" : "width");
        assert(n > 0 && (size_t)n < sizeof html);
        view = page(html);
        assert((column ? fill(view,"a")->h : fill(view,"a")->w) == 46 &&
               (column ? fill(view,"b")->h : fill(view,"b")->w) == 44 &&
               (column ? fill(view,"b")->y : fill(view,"b")->x) == 46);
        sb_view_destroy(view);
    }
}
static void auto_margin_and_justify(void) {
    for (int column = 0; column < 2; ++column) for (int margin = 0; margin < 2; ++margin) {
        char html[768];
        int n = snprintf(html, sizeof html,
            "<div style='display:flex;flex-direction:%s;width:%dpx;height:%dpx;%s'>"
            "<div id=a style='flex:.25 1 0px;background:#aa0000'></div>"
            "<div id=b style='flex:.25 1 0px;%s;background:#aa0000'></div></div>",
            column ? "column" : "row", column ? 10 : 100, column ? 100 : 10,
            margin ? "" : "justify-content:flex-end", margin ? (column ? "margin-top:auto" : "margin-left:auto") : "");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        assert((column ? fill(view,"a")->y : fill(view,"a")->x) == (margin ? 0 : 50) &&
               (column ? fill(view,"b")->y : fill(view,"b")->x) == 75);
        sb_view_destroy(view);
    }
}
/* A 103px main axis produces a half-pixel boundary in both growth and
 * shrinkage; physical low/high edges snap to 52/51 at 100% zoom. */
static void odd_edges(void) {
    for (int column = 0; column < 2; ++column) for (int reverse = 0; reverse < 2; ++reverse)
        for (int shrink = 0; shrink < 2; ++shrink) {
            char html[768];
            const char *item = shrink ? "flex:0 .5 80px;min-width:0;min-height:0" : "flex:.5 1 0px";
            int n = snprintf(html, sizeof html,
                "<div style='display:flex;flex-direction:%s%s;width:%dpx;height:%dpx'>"
                "<div id=a style='%s;background:#aa0000'></div>"
                "<div id=b style='%s;background:#aa0000'></div></div>",
                column ? "column" : "row", reverse ? "-reverse" : "",
                column ? 10 : 103, column ? 103 : 10, item, item);
            assert(n > 0 && (size_t)n < sizeof html);
            sb_view *view = page(html);
            for (int zoom = 1; zoom <= 2; ++zoom) {
                assert(!sb_view_set_zoom(view, zoom * 100));
                int extent = 103 * zoom, half = (extent+1)/2;
                const sb_command *a = fill(view, "a"), *b = fill(view, "b");
                assert((column ? a->y : a->x) == (reverse ? half : 0) &&
                       (column ? a->h : a->w) == (reverse ? extent-half : half));
                assert((column ? b->y : b->x) == (reverse ? 0 : half) &&
                       (column ? b->h : b->w) == (reverse ? half : extent-half));
            }
            sb_view_destroy(view);
        }
}
static void delayed_growth(void) {
    for (int column = 0; column < 2; ++column) for (int reverse = 0; reverse < 2; ++reverse) {
        char html[768];
        int n = snprintf(html, sizeof html,
            "<div style='display:flex;flex-direction:%s%s;width:%dpx;height:%dpx'>"
            "<div id=a style='flex:.25 1 8px;min-%s:56px;background:#aa0000'></div>"
            "<div id=b style='flex:.25 1 8px;background:#aa0000'></div></div>",
            column ? "column" : "row", reverse ? "-reverse" : "",
            column ? 10 : 80, column ? 80 : 10, column ? "height" : "width");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        const sb_command *a = fill(view, "a"), *b = fill(view, "b");
        assert((column ? a->h : a->w) == 56 && (column ? b->h : b->w) == 24);
        assert((column ? a->y : a->x) == (reverse ? 24 : 0) &&
               (column ? b->y : b->x) == (reverse ? 0 : 56));
        sb_view_destroy(view);
    }
}

int main(void) {
    fractional_distribution(); freezing(); auto_margin_and_justify(); odd_edges(); delayed_growth();
    puts("fractional flex factor geometry passed"); return 0;
}
