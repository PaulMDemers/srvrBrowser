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
static void edge_snapping(void) {
    const char *html = "<div style='position:relative;width:103px;height:30px'>"
        "<div id=left style='position:absolute;left:0;top:0;width:50%;height:10px;background:red'></div>"
        "<div id=right style='position:absolute;right:0;top:10px;width:50%;height:10px;background:blue'></div>"
        "<div id=center style='position:absolute;left:0;right:0;top:20px;margin:auto;"
        "width:62.5%;height:10px;background:green'></div></div>";
    sb_view *view = page(html);
    assert(fill(view,"left")->x == 0 && fill(view,"left")->w == 52);
    assert(fill(view,"right")->x == 52 && fill(view,"right")->w == 51);
    assert(fill(view,"center")->x == 19 && fill(view,"center")->w == 65);
    assert(!sb_view_set_zoom(view, 200));
    assert(fill(view,"left")->x == 0 && fill(view,"left")->w == 103);
    assert(fill(view,"right")->x == 103 && fill(view,"right")->w == 103);
    assert(fill(view,"center")->x == 39 && fill(view,"center")->w == 128);
    sb_view_destroy(view);
}
static void limits_and_border_box(void) {
    const char *html = "<div style='width:100px'>"
        "<div id=a style='height:10px;width:25%;min-width:62.5%;max-width:40%;background:red'></div>"
        "<div id=b style='height:10px;width:80%;max-width:37.5%;background:blue'></div></div>";
    sb_view *view = page(html);
    assert(fill(view,"a")->w == 63 && fill(view,"b")->w == 38);
    sb_view_destroy(view);
    html = "<div style='width:103px'><div id=a style='width:50%;height:20px;"
        "box-sizing:border-box;padding:10px;border:2px solid black;background:red'>"
        "<div id=b style='width:50%;height:5px;background:blue'></div></div></div>";
    view = page(html);
    assert(fill(view,"a")->w == 52 && fill(view,"b")->w == 14);
    sb_view_destroy(view);
}
static void formatting_contexts(void) {
    const char *containers[] = {"display:flex;width:103px;height:20px",
        "display:grid;width:103px;height:20px;grid-template-columns:103px;grid-template-rows:20px",
        "width:103px;height:20px"};
    for (size_t i = 0; i < sizeof containers / sizeof containers[0]; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html,
            "<div style='%s'><div id=a style='%swidth:50%%;height:10px;"
            "flex-shrink:0;background:red'></div></div>", containers[i], i == 2 ? "float:left;" : "");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        assert(fill(view,"a")->x == 0 && fill(view,"a")->w == 52);
        sb_view_destroy(view);
    }
}
static void rollback(void) {
    const char html[] = "<style>.root{width:10px;height:10px;background:red}"
        "@media (min-width:200px){.root{width:10000px}}</style>"
        "<div id=root class=root><div style='width:1000%'><div style='width:1000%'>"
        "<div style='width:1000%'><div style='width:1000%'><div style='width:1000%'>"
        "<div style='width:1000%'>Keep</div></div></div></div></div></div></div>";
    sb_view *view = page(html);
    assert(fill(view,"root")->w == 10 && strstr(sb_view_text(view), "Keep"));
    size_t start = (size_t)(strstr(sb_view_text(view), "Keep") - sb_view_text(view));
    assert(!sb_view_select(view, start, start + 4));
    sb_command *commands = view->layout.commands;
    size_t count = view->layout.count, used = view->used;
    uint64_t generation = view->parses;
    assert(sb_view_layout(view, 220) == -1);
    assert(view->layout.commands == commands && view->layout.count == count &&
           view->layout.width == 160 && view->used == used && view->parses == generation &&
           fill(view,"root")->w == 10 && strstr(sb_view_text(view), "Keep"));
    size_t selected = 0;
    assert(sb_view_selection(view, &selected) && selected == 4);
    sb_view_destroy(view);
}
/* The fractional bases fit exactly as a line before snapping. Snap each
 * cumulative physical edge, not each item independently. */
static void flex_fractional_edges(void) {
    static const struct {
        int width, count;
        const char *widths[4];
        int x[2][2][4], w[2][2][4]; /* direction, zoom, item */
    } cases[] = {
        {103, 2, {"50%", "50%"},
         {{{0,52}, {0,103}}, {{52,0}, {103,0}}},
         {{{52,51}, {103,103}}, {{51,52}, {103,103}}}},
        {103, 3, {"12.5%", "37.5%", "50%"},
         {{{0,13,52}, {0,26,103}}, {{90,52,0}, {180,103,0}}},
         {{{13,39,51}, {26,77,103}}, {{13,38,52}, {26,77,103}}}},
        {101, 4, {"25%", "25%", "25%", "25%"},
         {{{0,25,51,76}, {0,51,101,152}}, {{76,51,25,0}, {152,101,51,0}}},
         {{{25,26,25,25}, {51,50,51,50}}, {{25,25,26,25}, {50,51,50,51}}}}
    };
    for (size_t c = 0; c < sizeof cases / sizeof cases[0]; ++c) for (int reverse = 0; reverse < 2; ++reverse) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<div style='display:flex;flex-wrap:wrap;flex-direction:%s;width:%dpx'>",
            reverse ? "row-reverse" : "row", cases[c].width);
        assert(n > 0 && (size_t)n < sizeof html);
        size_t used = (size_t)n;
        for (int i = 0; i < cases[c].count; ++i) {
            n = snprintf(html + used, sizeof html - used,
                "<div id=n%d style='width:%s;height:10px;flex-shrink:0;background:#aa0000'></div>",
                i, cases[c].widths[i]);
            assert(n > 0 && (size_t)n < sizeof html - used);
            used += (size_t)n;
        }
        assert(used + sizeof "</div>" <= sizeof html);
        strcpy(html + used, "</div>");
        sb_view *view = page(html);
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(view, zoom * 100));
            for (int i = 0; i < cases[c].count; ++i) {
                char id[8];
                snprintf(id, sizeof id, "n%d", i);
                const sb_command *r = fill(view, id);
                assert(r->x == cases[c].x[reverse][zoom-1][i] && r->y == 0 &&
                       r->w == cases[c].w[reverse][zoom-1][i] && r->h == 10 * zoom);
            }
        }
        sb_view_destroy(view);
    }
}

int main(void) {
    edge_snapping(); limits_and_border_box(); formatting_contexts(); rollback();
    flex_fractional_edges();
    puts("percentage width geometry passed"); return 0;
}
