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

static void half_basis_wrap(void) {
    for (int column = 0; column < 2; ++column) for (int reverse = 0; reverse < 2; ++reverse)
        for (int wrap = 0; wrap < 2; ++wrap) {
            char html[1024];
            int n = snprintf(html, sizeof html,
                "<div style='display:flex;flex-direction:%s%s;flex-wrap:%s;align-content:start;"
                "width:%dpx;height:%dpx'>"
                "<div id=a style='flex:0 0 50%%;%s:10px;background:#aa0000'></div>"
                "<div id=b style='flex-basis:50%%;flex-grow:0;flex-shrink:0;%s:10px;background:#aa0000'></div>"
                "%s</div>", column ? "column" : "row", reverse ? "-reverse" : "",
                wrap ? "wrap" : "nowrap", column ? 20 : 103, column ? 103 : 20,
                column ? "width" : "height", column ? "width" : "height",
                wrap ? (column ? "<div id=c style='flex:0 0 50%;width:10px;background:#aa0000'></div>" :
                                 "<div id=c style='flex:0 0 50%;height:10px;background:#aa0000'></div>") : "");
            assert(n > 0 && (size_t)n < sizeof html);
            sb_view *view = page(html);
            for (int zoom = 1; zoom <= 2; ++zoom) {
                assert(!sb_view_set_zoom(view, zoom * 100));
                int extent = 103 * zoom, half = (extent + 1) / 2;
                int start[] = {reverse ? half : 0, reverse ? 0 : half, reverse ? half : 0};
                int size[] = {reverse ? extent-half : half, reverse ? half : extent-half,
                              reverse ? extent-half : half};
                for (int i = 0; i < (wrap ? 3 : 2); ++i) {
                    char id[] = {(char)('a'+i), 0};
                    const sb_command *r = fill(view, id);
                    int main_pos = column ? r->y : r->x, main_size = column ? r->h : r->w;
                    int cross_pos = column ? r->x : r->y, cross_size = column ? r->w : r->h;
                    assert(main_pos == start[i] && main_size == size[i] &&
                           cross_pos == (i == 2 ? 10 * zoom : 0) && cross_size == 10 * zoom);
                }
            }
            sb_view_destroy(view);
        }
}
static void fractional_edges(void) {
    const char *basis[] = {"12.5%", "37.5%", "50%"};
    const int numerators[] = {0,1,4,8}; /* eighths of the containing main size */
    for (int column = 0; column < 2; ++column) for (int reverse = 0; reverse < 2; ++reverse) {
        char html[768];
        int n = snprintf(html, sizeof html, "<div style='display:flex;flex-direction:%s%s;"
            "width:%dpx;height:%dpx'>", column ? "column" : "row", reverse ? "-reverse" : "",
            column ? 10 : 103, column ? 103 : 10);
        assert(n > 0 && (size_t)n < sizeof html); size_t used = (size_t)n;
        for (int i = 0; i < 3; ++i) {
            n = snprintf(html + used, sizeof html - used,
                "<div id=n%d style='flex:0 0 %s;flex:0 0 1..5%%;background:#aa0000'></div>", i, basis[i]);
            assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
        }
        assert(used + sizeof "</div>" <= sizeof html); strcpy(html + used, "</div>");
        sb_view *view = page(html);
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(view, zoom * 100)); int extent = 103 * zoom;
            for (int i = 0; i < 3; ++i) {
                int begin = numerators[i], end = numerators[i+1];
                int first = ((reverse ? 8-end : begin) * extent + 4) / 8;
                int last = ((reverse ? 8-begin : end) * extent + 4) / 8;
                char id[8]; snprintf(id, sizeof id, "n%d", i);
                const sb_command *r = fill(view, id);
                assert((column ? r->y : r->x) == first && (column ? r->h : r->w) == last-first);
            }
        }
        sb_view_destroy(view);
    }
}
static void bounds_and_indefinite(void) {
    for (int column = 0; column < 2; ++column) {
        char html[768];
        int n = snprintf(html, sizeof html,
            "<div style='display:flex;flex-direction:%s;width:%dpx;height:%dpx'>"
            "<div id=a style='flex:0 0 62.5%%;box-sizing:border-box;padding:5px;border:2px solid black;"
            "max-%s:30px;background:#aa0000'></div>"
            "<div id=b style='flex:0 0 37.5%%;min-%s:45px;background:#aa0000'></div></div>",
            column ? "column" : "row", column ? 20 : 100, column ? 100 : 20,
            column ? "height" : "width", column ? "height" : "width");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        const sb_command *a = fill(view,"a"), *b = fill(view,"b");
        assert((column ? a->h : a->w) == 30 && (column ? b->h : b->w) == 45 &&
               (column ? b->y : b->x) == 30);
        sb_view_destroy(view);
    }
    /* Indefinite percentage bases use content even when height disagrees;
     * an explicit zero length still supplies a definite zero basis. */
    const char *html = "<div style='display:flex;flex-direction:column;width:40px'>"
        "<div id=a style='flex:0 0 12.5%;height:5px;min-height:0;background:#aa0000'>"
        "<div style='height:20px'></div></div>"
        "<div id=b style='flex:0 0 0%;height:7px;min-height:0;background:#aa0000'>"
        "<div style='height:20px'></div></div>"
        "<div id=c style='flex:0 0 0px;height:9px;min-height:0;background:#aa0000'>"
        "<div style='height:20px'></div></div></div>";
    sb_view *view = page(html);
    assert(fill(view,"a")->h == 20 && fill(view,"b")->y == 20 && fill(view,"b")->h == 20 &&
           fill(view,"c")->y == 40 && fill(view,"c")->h == 0);
    sb_view_destroy(view);

    /* The actual snapped flex item height becomes the 100% child basis. */
    html = "<div style='display:flex;flex-direction:column;flex-wrap:wrap;"
        "width:20px;height:103px;align-content:start'>"
        "<div id=a style='flex:0 0 50%;width:10px;background:#aa0000'>"
        "<div id=x style='height:100%;background:#aa0000'></div></div>"
        "<div id=b style='flex:0 0 50%;width:10px;background:#aa0000'>"
        "<div id=y style='height:100%;background:#aa0000'></div></div></div>";
    view = page(html);
    assert(fill(view,"a")->y == 0 && fill(view,"a")->h == 52 && fill(view,"x")->h == 52 &&
           fill(view,"b")->y == 52 && fill(view,"b")->h == 51 && fill(view,"y")->h == 51);
    sb_view_destroy(view);
}
int main(void) {
    half_basis_wrap(); fractional_edges(); bounds_and_indefinite();
    puts("fractional percentage flex basis geometry passed"); return 0;
}
