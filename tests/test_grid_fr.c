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
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL)
                    return &view->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void tracks(const char *definition, int extent, int gap, const char *align,
                   int count, const int *positions, const int *sizes) {
    for (int row = 0; row < 2; ++row) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<div style='display:grid;width:%dpx;height:%dpx;grid-template-%s:%s;"
            "grid-template-%s:10px;gap:%dpx;%s-content:%s'>",
            row ? 10 : extent, row ? extent : 10, row ? "rows" : "columns", definition,
            row ? "columns" : "rows", gap, row ? "align" : "justify", align);
        assert(n > 0 && (size_t)n < sizeof html); size_t used = (size_t)n;
        for (int i = 0; i < count; ++i) {
            n = snprintf(html + used, sizeof html - used,
                "<div id=n%d style='background:#aa0000'></div>", i);
            assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
        }
        assert(used + sizeof "</div>" <= sizeof html); strcpy(html + used, "</div>");
        sb_view *view = page(html);
        for (int i = 0; i < count; ++i) {
            char id[8]; snprintf(id, sizeof id, "n%d", i); const sb_command *r = fill(view,id);
            assert((row ? r->y : r->x) == positions[i] && (row ? r->h : r->w) == sizes[i]);
        }
        sb_view_destroy(view);
    }
}
static void definite_tracks(void) {
    const int p2[] = {0,25}, s2[] = {25,75};
    tracks(".25fr .75fr",100,0,"start",2,p2,s2);
    const int p3[] = {0,0,75}, s3[] = {0,75,25};
    tracks("0fr 1.5fr .5fr",100,0,"start",3,p3,s3);
    const int pc[] = {25,50}, sc[] = {25,25};
    tracks("repeat(2,.25fr)",100,0,"center",2,pc,sc);
    const int pe[] = {50,75};
    tracks(".25fr .25fr",100,0,"end",2,pe,sc);
    const int pm[] = {0,24,48,76}, sm[] = {20,20,24,24};
    tracks("20px 20% .5fr .5fr",100,4,"start",4,pm,sm);
}
static void odd_edges(void) {
    for (int row = 0; row < 2; ++row) {
        char html[512];
        int n = snprintf(html, sizeof html,
            "<div style='display:grid;width:%dpx;height:%dpx;grid-template-%s:repeat(2,.5fr);"
            "grid-template-%s:10px'><div id=a style='background:#aa0000'></div>"
            "<div id=b style='background:#aa0000'></div></div>",
            row ? 10 : 103, row ? 103 : 10, row ? "rows" : "columns", row ? "columns" : "rows");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(view, zoom * 100));
            int extent = 103*zoom, edge = (extent+1)/2;
            const sb_command *a = fill(view,"a"), *b = fill(view,"b");
            assert((row ? a->y : a->x) == 0 && (row ? a->h : a->w) == edge &&
                   (row ? b->y : b->x) == edge && (row ? b->h : b->w) == extent-edge);
        }
        sb_view_destroy(view);
    }
}
static void indefinite_rows(void) {
    /* The largest intrinsic contribution per fraction is 15, hence row
     * sizes 15 and 30; the 20px child does not cap the second track. */
    const char html[] = "<div id=grid style='display:grid;width:30px;grid-template-columns:30px;"
        "grid-template-rows:1fr 2fr;background:#eeeeee'>"
        "<div id=a style='background:#aa0000'><div style='height:15px'></div></div>"
        "<div id=b style='background:#aa0000'><div style='height:20px'></div></div></div>";
    sb_view *view = page(html);
    assert(fill(view,"grid")->h == 45 && fill(view,"a")->y == 0 && fill(view,"a")->h == 15 &&
           fill(view,"b")->y == 15 && fill(view,"b")->h == 30);
    assert(!sb_view_set_zoom(view, 200));
    assert(fill(view,"grid")->h == 90 && fill(view,"a")->h == 30 && fill(view,"b")->h == 60);
    sb_view_destroy(view);
}
static void implicit_and_constrained_rows(void) {
    const char *html = "<div style='display:grid;width:20px;height:100px;grid-template-columns:20px;"
        "grid-template-rows:1fr 2fr;row-gap:5px'>"
        "<div id=a style='background:#aa0000'><div style='height:30px'></div></div>"
        "<div id=b style='background:#aa0000'><div style='height:10px'></div></div>"
        "<div id=c style='background:#aa0000'><div style='height:15px'></div></div></div>";
    sb_view *view = page(html);
    assert(fill(view,"a")->y == 0 && fill(view,"a")->h == 30 &&
           fill(view,"b")->y == 35 && fill(view,"b")->h == 45 &&
           fill(view,"c")->y == 85 && fill(view,"c")->h == 15);
    sb_view_destroy(view);
    const char *limits[] = {"min-height:90px", "max-height:39px"};
    const int first[] = {30,15}, second[] = {60,24}, total[] = {90,39};
    for (size_t i = 0; i < 2; ++i) {
        char input[768];
        int n = snprintf(input, sizeof input,
            "<div id=grid style='display:grid;width:30px;grid-template-columns:30px;"
            "grid-template-rows:1fr 2fr;%s;background:#eeeeee'>"
            "<div id=a style='background:#aa0000'><div style='height:15px'></div></div>"
            "<div id=b style='background:#aa0000'><div style='height:20px'></div></div></div>",
            limits[i]);
        assert(n > 0 && (size_t)n < sizeof input);
        view = page(input);
        assert(fill(view,"grid")->h == total[i] && fill(view,"a")->y == 0 &&
               fill(view,"a")->h == first[i] && fill(view,"b")->y == first[i] &&
               fill(view,"b")->h == second[i]);
        sb_view_destroy(view);
    }
}
static void large_auto_row_rollback(void) {
    const char html[] = "<div style='display:grid;width:20px;grid-template-columns:20px;"
        "grid-template-rows:1fr 32767fr'><div style='height:32767px'></div>"
        "<div>Keep</div></div>";
    sb_view *view = page(html);
    assert(strstr(sb_view_text(view), "Keep"));
    size_t start = (size_t)(strstr(sb_view_text(view), "Keep") - sb_view_text(view));
    assert(!sb_view_select(view, start, start + 4));
    sb_command *commands = view->layout.commands;
    size_t count = view->layout.count, used = view->used;
    uint64_t generation = view->parses;
    int height = view->layout.height;
    assert(sb_view_set_zoom(view, 300) == -1);
    assert(view->layout.commands == commands && view->layout.count == count &&
           view->layout.zoom == 100 && view->layout.height == height && view->used == used &&
           view->parses == generation && strstr(sb_view_text(view), "Keep"));
    size_t selected = 0;
    assert(sb_view_selection(view, &selected) && selected == 4);
    sb_view_destroy(view);
}

/* Chrome and WebKit intrinsic fractional-row measurement: the container
 * snaps to 17px, while the occupied rows snap to 2px and 13px. */
static void fractional_intrinsic_rows(void) {
    const char html[] = "<div id=grid style='display:grid;width:30px;grid-template-columns:30px;"
        "grid-template-rows:.5fr 1.5fr;background:#eeeeee'>"
        "<div id=a style='background:#aa0000'><div style='height:2px'></div></div>"
        "<div id=b style='background:#aa0000'><div style='height:13px'></div></div></div>";
    sb_view *view = page(html);
    assert(fill(view,"grid")->h == 17 && fill(view,"a")->y == 0 && fill(view,"a")->h == 2 &&
           fill(view,"b")->y == 2 && fill(view,"b")->h == 13);
    sb_view_destroy(view);
}

int main(void) {
    definite_tracks(); odd_edges(); indefinite_rows(); implicit_and_constrained_rows();
    large_auto_row_rollback(); fractional_intrinsic_rows();
    puts("fractional grid fr geometry passed"); return 0;
}
