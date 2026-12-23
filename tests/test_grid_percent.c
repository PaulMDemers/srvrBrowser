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
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 180));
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
static void odd_edges_and_repeat(void) {
    const char html[] = "<div style='display:grid;width:103px;height:103px;"
        "grid-template-columns:repeat(2,25%) 50%;grid-template-rows:repeat(2,25%) 50%;"
        "align-content:start'>"
        "<div id=a style='background:#aa0000'></div><div id=b style='background:#aa0000'></div>"
        "<div id=c style='background:#aa0000'></div><div id=d style='background:#aa0000'></div>"
        "<div id=e style='background:#aa0000'></div><div id=f style='background:#aa0000'></div>"
        "<div id=g style='background:#aa0000'></div><div id=h style='background:#aa0000'></div>"
        "<div id=i style='background:#aa0000'></div></div>";
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        int total = 103 * zoom, edges[] = {0, (total+2)/4, (total+1)/2, total};
        for (int i = 0; i < 9; ++i) {
            char id[] = {(char)('a'+i), 0}; const sb_command *r = fill(view, id);
            int row = i/3, col = i%3;
            assert(r->x == edges[col] && r->w == edges[col+1]-edges[col] &&
                   r->y == edges[row] && r->h == edges[row+1]-edges[row]);
        }
    }
    sb_view_destroy(view);
}
static void mixed_tracks(void) {
    const char html[] = "<div style='display:grid;width:100px;height:20px;"
        "grid-template-columns:20% 10px 1fr 2fr;grid-template-rows:100%;gap:4px'>"
        "<div id=a style='background:#aa0000'></div><div id=b style='background:#aa0000'></div>"
        "<div id=c style='background:#aa0000'></div><div id=d style='background:#aa0000'></div></div>";
    const int x[2][4] = {{0,24,38,61}, {0,48,76,123}};
    const int w[2][4] = {{20,10,19,39}, {40,20,39,77}};
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        for (int i = 0; i < 4; ++i) {
            char id[] = {(char)('a'+i), 0}; const sb_command *r = fill(view, id);
            assert(r->x == x[zoom-1][i] && r->w == w[zoom-1][i] && r->h == 20*zoom);
        }
    }
    sb_view_destroy(view);
}
static void content_box_and_descendant(void) {
    const char html[] = "<div style='display:grid;width:100px;height:80px;padding:10px;"
        "border:2px solid black;grid-template-columns:50% 50%;grid-template-rows:50% 50%'>"
        "<div id=a style='background:#aa0000'><div id=child style='width:50%;height:50%;"
        "background:#0000aa'></div></div><div id=b style='background:#aa0000'></div>"
        "<div id=c style='background:#aa0000'></div></div>";
    sb_view *view = page(html);
    assert(fill(view,"a")->x == 12 && fill(view,"a")->y == 12 &&
           fill(view,"a")->w == 50 && fill(view,"a")->h == 40);
    assert(fill(view,"b")->x == 62 && fill(view,"b")->w == 50 && fill(view,"c")->y == 52);
    assert(fill(view,"child")->x == 12 && fill(view,"child")->y == 12 &&
           fill(view,"child")->w == 25 && fill(view,"child")->h == 20);
    sb_view_destroy(view);
}
static void zero_overflow_and_indefinite(void) {
    const char html[] = "<div style='display:grid;width:100px;height:80px;"
        "grid-template-columns:150% 0%;grid-template-rows:0% 150%;align-content:start'>"
        "<div id=a style='background:#aa0000'></div><div id=b style='background:#aa0000'></div>"
        "<div id=c style='background:#aa0000'></div><div id=d style='background:#aa0000'></div></div>";
    sb_view *view = page(html);
    assert(fill(view,"a")->w == 150 && fill(view,"a")->h == 0);
    assert(fill(view,"b")->x == 150 && fill(view,"b")->w == 0);
    assert(fill(view,"c")->y == 0 && fill(view,"c")->h == 120);
    assert(fill(view,"d")->x == 150 && fill(view,"d")->w == 0 && fill(view,"d")->h == 120);
    sb_view_destroy(view);
    /* The children supply a 30px intrinsic height. The second row then
     * starts halfway down, even though the first item is just 10px. */
    const char *auto_rows = "<div style='display:grid;width:50px;grid-template-columns:50px;"
        "grid-template-rows:50% 50%'><div id=a style='height:10px;background:#aa0000'></div>"
        "<div id=b style='height:20px;background:#aa0000'></div></div>";
    view = page(auto_rows);
    assert(fill(view,"a")->y == 0 && fill(view,"a")->h == 10 &&
           fill(view,"b")->y == 15 && fill(view,"b")->h == 20);
    sb_view_destroy(view);
}
/* Centering is applied before cumulative track edges are snapped. */
static void centered_edges(void) {
    const char html[] = "<div style='display:grid;width:103px;height:103px;place-content:center;"
        "grid-template-columns:25% 25%;grid-template-rows:25% 25%;gap:0'>"
        "<div id=a style='background:#aa0000'></div><div id=b style='background:#aa0000'></div>"
        "<div id=c style='background:#aa0000'></div><div id=d style='background:#aa0000'></div></div>";
    const int edges[2][3] = {{26,52,77}, {52,103,155}};
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        for (int i = 0; i < 4; ++i) {
            char id[] = {(char)('a'+i), 0};
            const sb_command *r = fill(view, id);
            int col = i%2, row = i/2;
            assert(r->x == edges[zoom-1][col] && r->y == edges[zoom-1][row] &&
                   r->w == edges[zoom-1][col+1]-edges[zoom-1][col] &&
                   r->h == edges[zoom-1][row+1]-edges[zoom-1][row]);
        }
    }
    sb_view_destroy(view);
}
static void oversized_reflow_rollback(void) {
    const char html[] = "<div id=grid style='display:grid;grid-template-columns:repeat(8,1000%);"
        "grid-template-rows:20px;background:#eeeeee'>"
        "<div style='background:#aa0000'>Keep</div></div>";
    sb_view *view = page(html);
    assert(fill(view, "grid")->w == 180 && strstr(sb_view_text(view), "Keep"));
    size_t start = (size_t)(strstr(sb_view_text(view), "Keep") - sb_view_text(view));
    assert(!sb_view_select(view, start, start + 4));
    sb_command *commands = view->layout.commands;
    size_t count = view->layout.count, used = view->used;
    uint64_t generation = view->parses;
    assert(sb_view_layout(view, INT_MAX / 2) == -1);
    assert(view->layout.commands == commands && view->layout.count == count &&
           view->layout.width == 180 && view->used == used && view->parses == generation &&
           fill(view, "grid")->w == 180 && strstr(sb_view_text(view), "Keep"));
    size_t selected = 0;
    assert(sb_view_selection(view, &selected) && selected == 4);
    sb_view_destroy(view);
}

/* Chrome for Testing: distributed fractional tracks retain their shared
 * subpixel origin before each physical edge is snapped. */
static void space_around_edges(void) {
    const char html[] = "<div style='display:grid;width:74px;height:74px;gap:2px;"
        "place-content:space-around;grid-template-columns:12.5% 37.5% 25%;"
        "grid-template-rows:12.5% 37.5% 25%'>"
        "<div id=a style='background:#aa0000'></div><div id=b style='background:#aa0000'></div>"
        "<div id=c style='background:#aa0000'></div><div id=d style='background:#aa0000'></div>"
        "<div id=e style='background:#aa0000'></div><div id=f style='background:#aa0000'></div>"
        "<div id=g style='background:#aa0000'></div><div id=h style='background:#aa0000'></div>"
        "<div id=i style='background:#aa0000'></div></div>";
    const int starts[] = {2,18,53}, sizes[] = {10,28,19};
    sb_view *view = page(html);
    for (int i = 0; i < 9; ++i) {
        char id[] = {(char)('a'+i), 0};
        const sb_command *r = fill(view, id);
        int col = i%3, row = i/3;
        assert(r->x == starts[col] && r->y == starts[row] &&
               r->w == sizes[col] && r->h == sizes[row]);
    }
    sb_view_destroy(view);
}

int main(void) {
    odd_edges_and_repeat(); mixed_tracks(); content_box_and_descendant(); zero_overflow_and_indefinite();
    centered_edges(); oversized_reflow_rollback(); space_around_edges();
    puts("percentage grid track geometry passed"); return 0;
}
