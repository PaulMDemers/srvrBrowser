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

/* Measured with Chrome for Testing. Parent and child fills have no borders;
 * outer padding makes offsetHeight equal the fill height. */
static void chrome_matrix(void) {
    static const char *contexts[] = {"", "min-height:100px", "height:100px",
        "height:100px;max-height:60px", "height:100px;box-sizing:border-box",
        "height:0", "height:101px"};
    static const char *rules[] = {"height:50%", "height:0%", "min-height:50%", "max-height:10%",
        "height:50%;min-height:70%;max-height:40%", "position:absolute;height:50%",
        "position:absolute;height:50%;min-height:75%;max-height:25%",
        "position:absolute;inset:0;height:auto;max-height:50%;margin:auto"};
    static const int outer[7][8] = {
        {100,100,100,100,100,80,80,80}, {120,120,120,120,120,120,120,120},
        {120,120,120,120,120,120,120,120}, {80,80,80,80,80,80,80,80},
        {100,100,100,100,100,100,100,100}, {20,20,20,20,20,20,20,20},
        {121,121,121,121,121,121,121,121}};
    static const int top[7][8] = {
        {10,10,10,10,10,10,10,20}, {10,10,10,10,10,10,10,30},
        {10,10,10,10,10,10,10,30}, {10,10,10,10,10,10,10,20},
        {10,10,10,10,10,10,10,25}, {10,10,10,10,10,10,10,5},
        {10,10,10,10,10,10,10,30}};
    static const int child[7][8] = {
        {20,20,20,20,20,40,60,40}, {20,20,20,20,20,60,90,60},
        {50,0,50,10,70,60,90,60}, {30,0,30,6,42,40,60,40},
        {40,0,40,8,56,50,75,50}, {0,0,20,0,0,10,15,10},
        {51,0,51,10,71,61,91,61}};
    for (size_t c = 0; c < 7; ++c) for (size_t r = 0; r < 8; ++r) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<style>body{margin:0}.outer{position:relative;width:100px;padding:10px;background:#eeeeee}"
            "a{display:block;width:30px;background:#aa0000}b{display:block;height:20px}"
            ".sibling{height:60px}</style><div id=outer class=outer style='%s'>"
            "<a id=child href=child style='%s'><b></b></a><div class=sibling></div></div>",
            contexts[c], rules[r]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        const sb_command *o = fill(view, "outer"), *a = fill(view, "child");
        if (o->h != outer[c][r] || a->y != top[c][r] || a->h != child[c][r])
            fprintf(stderr, "height matrix %zu,%zu: outer=%d child y=%d h=%d\n",
                    c, r, o->h, a->y, a->h);
        assert(o->h == outer[c][r] && a->y == top[c][r] && a->h == child[c][r]);
        sb_view_destroy(view);
    }
}
static void zero_and_nesting(void) {
    const char *indefinite = "<div id=outer style='min-height:100px;background:#eeeeee'>"
        "<div id=a style='height:0%;background:#aa0000'><div style='height:20px'></div></div>"
        "<div id=b style='height:0px;background:#0000aa'><div style='height:20px'></div></div></div>";
    sb_view *view = page(indefinite);
    assert(fill(view,"outer")->h == 100 && fill(view,"a")->h == 20 && fill(view,"b")->h == 0);
    sb_view_destroy(view);
    const char *nested = "<div style='height:100px;max-height:60px'>"
        "<div id=a style='height:50%;background:#aa0000'>"
        "<div id=b style='height:50%;background:#0000aa'></div></div></div>";
    view = page(nested);
    assert(fill(view,"a")->h == 30 && fill(view,"b")->h == 15);
    assert(!sb_view_set_zoom(view, 200));
    assert(fill(view,"a")->h == 60 && fill(view,"b")->h == 30);
    sb_view_destroy(view);
    /* A block stretched by opposing absolute insets is a definite basis. */
    const char *forced = "<div style='position:relative;height:100px;width:100px'>"
        "<div id=a style='position:absolute;top:10px;bottom:10px;width:50px;background:#aa0000'>"
        "<div id=b style='height:50%;background:#0000aa'></div></div></div>";
    view = page(forced);
    assert(fill(view,"a")->y == 10 && fill(view,"a")->h == 80 && fill(view,"b")->h == 40);
    sb_view_destroy(view);
}
static void flex_and_grid_bases(void) {
    const char *containers[] = {
        "display:flex;width:100px;height:100px",
        "display:flex;flex-direction:column;width:100px;height:100px",
        ("display:grid;width:100px;height:100px;grid-template-columns:50px 50px;"
         "grid-template-rows:100px")
    };
    for (size_t i = 0; i < sizeof containers / sizeof containers[0]; ++i) {
        char html[768];
        int n = snprintf(html, sizeof html,
            "<div style='%s'><div id=a style='width:20px;height:50%%;flex-shrink:0;"
            "min-height:0;background:#aa0000'></div><div id=b style='width:20px;height:50%%;"
            "flex-shrink:0;min-height:70%%;max-height:40%%;background:#0000aa'></div></div>",
            containers[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        assert(fill(view, "a")->h == 50 && fill(view, "b")->h == 70);
        assert(fill(view, "a")->y == 0 && fill(view, "b")->y == (i == 1 ? 50 : 0));
        sb_view_destroy(view);
    }
}
static void border_box_rounding(void) {
    const char *html = "<div style='height:101px;width:100px'>"
        "<div id=a style='height:50%;box-sizing:border-box;padding:10px;"
        "border:2px solid black;background:#aa0000'>"
        "<div id=b style='height:50%;background:#0000aa'></div></div></div>";
    sb_view *view = page(html);
    /* 50.5 rounds to 51; 51 - 24 edges leaves 27, half rounds to 14. */
    assert(fill(view, "a")->h == 51 && fill(view, "b")->h == 14);
    assert(!sb_view_set_zoom(view, 200));
    /* Resolve percentages in scaled coordinates before rounding. */
    assert(fill(view, "a")->h == 101 && fill(view, "b")->h == 27);
    sb_view_destroy(view);
}
static void oversized_reflow_rollback(void) {
    const char html[] = "<style>.root{height:10px;width:30px;background:#aa0000}"
        "@media (min-width:200px){.root{height:10000px}}</style>"
        "<div id=root class=root><div style='height:1000%'><div style='height:1000%'>"
        "<div style='height:1000%'><div style='height:1000%'><div style='height:1000%'>"
        "<div style='height:1000%'>Keep</div></div></div></div></div></div></div>";
    sb_view *view = page(html);
    assert(fill(view, "root")->h == 10 && strstr(sb_view_text(view), "Keep"));
    size_t start = (size_t)(strstr(sb_view_text(view), "Keep") - sb_view_text(view));
    assert(!sb_view_select(view, start, start + 4));
    sb_command *commands = view->layout.commands;
    size_t count = view->layout.count, used = view->used;
    uint64_t generation = view->parses;
    assert(sb_view_layout(view, 220) == -1);
    assert(view->layout.commands == commands && view->layout.count == count &&
           view->layout.width == 160 && view->used == used && view->parses == generation &&
           fill(view, "root")->h == 10 && strstr(sb_view_text(view), "Keep"));
    size_t selected = 0;
    assert(sb_view_selection(view, &selected) && selected == 4);
    sb_view_destroy(view);
}

/* Assert snapped painted edges rather than rounded DOM offsetHeight: the
 * two edges can round differently for fractional used heights. */
static void vertical_edge_snapping(void) {
    static const struct {
        const char *style;
        int y, height, zoom_y, zoom_height;
    } cases[] = {
        {"left:0;bottom:0;height:50%", 28,27, 55,55},
        {"inset:0;margin:auto;max-height:50%", 14,27, 28,55},
        {"inset:0;margin:auto;max-height:62.5%", 10,35, -1,-1}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html,
            "<div style='position:relative;width:100px;height:55px'>"
            "<div id=a style='position:absolute;width:20px;background:#aa0000;%s'></div></div>",
            cases[i].style);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        const sb_command *r = fill(view, "a");
        assert(r->y == cases[i].y && r->h == cases[i].height);
        if (cases[i].zoom_y >= 0) {
            assert(!sb_view_set_zoom(view, 200));
            r = fill(view, "a");
            assert(r->y == cases[i].zoom_y && r->h == cases[i].zoom_height);
        }
        sb_view_destroy(view);
    }
}

int main(void) {
    chrome_matrix(); zero_and_nesting(); flex_and_grid_bases(); border_box_rounding();
    oversized_reflow_rollback(); vertical_edge_snapping();
    puts("percentage block height geometry passed"); return 0;
}
