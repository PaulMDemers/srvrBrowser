#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Chrome's near and far edges are rounded separately. The grid items and
 * their 100% descendants must use the unsnapped area for percentages. */
typedef struct {
    const char *name, *columns, *rows, *column, *row, *alignment;
    int gap, width_percent, height_percent;
    int edges[2][4]; /* left, top, right, bottom at 100% and 200% */
} case_data;

static const sb_command *fill(const sb_view *view, uint32_t color) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_FILL && c->color == color) return c;
    }
    assert(!"missing color fill");
    return NULL;
}

static void check(const case_data *test, int width, int height) {
    char html[1024];
    int length = snprintf(html, sizeof html,
        "<!doctype html><style>body{margin:0;background:white}"
        "#g{display:grid;width:%dpx;height:%dpx;grid-template-columns:%s;"
        "grid-template-rows:%s;gap:%dpx}"
        "#a{display:block;grid-column:%s;grid-row:%s;width:%d%%;height:%d%%;"
        "justify-self:%s;align-self:%s;background:green}"
        "#b{width:100%%;height:100%%;background:blue}</style>"
        "<div id=g><a id=a href=target><div id=b></div></a></div>",
        width, height, test->columns, test->rows, test->gap, test->column, test->row,
        test->width_percent, test->height_percent, test->alignment, test->alignment);
    assert(length > 0 && (size_t)length < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)length));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, 100 * z) && !sb_view_layout(view, 150 * z));
        const int *e = test->edges[z - 1];
        const sb_command *item = fill(view, 0x008000), *child = fill(view, 0x0000ff);
        assert(item->x == e[0] && item->y == e[1]);
        assert(item->x + item->w == e[2] && item->y + item->h == e[3]);
        assert(child->x == e[0] && child->y == e[1]);
        assert(child->x + child->w == e[2] && child->y + child->h == e[3]);
        uint32_t pixels[150 * 2 * 150 * 2];
        struct desk_canvas canvas;
        int side = 150 * z;
        assert(!desk_canvas_init(&canvas, pixels, side, side, side));
        assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, side, side}, 0));
        int x = (e[0] + e[2]) / 2, y = (e[1] + e[3]) / 2;
        assert(pixels[y * side + x] == 0x0000ff);
        size_t link = sb_view_link_at(view, x, y);
        assert(link && !strcmp(sb_view_link_href(view, link), "target"));
        assert(!sb_view_link_at(view, e[2], y));
    }
    sb_view_destroy(view);
    printf("%s: geometry, paint, hit at both zooms\n", test->name);
}

/* Percentage constraints use the same unsnapped area as the preferred size.
 * Separate item and descendant rectangles cover both box-sizing modes. */
typedef struct {
    const char *name, *style;
    int position;
    int item[2][4], child[2][4];
} constraint_case;

static const constraint_case constraints[] = {
    {"first min width", "width:60%;height:100%;min-width:60%", 1,
     {{0,0,18,31},{0,0,37,61}}, {{0,0,18,31},{0,0,37,61}}},
    {"first max width", "width:100%;height:100%;max-width:60%", 1,
     {{0,0,18,31},{0,0,37,61}}, {{0,0,18,31},{0,0,37,61}}},
    {"first min height", "width:100%;height:60%;min-height:60%", 1,
     {{0,0,31,18},{0,0,61,37}}, {{0,0,31,18},{0,0,61,37}}},
    {"first max height", "width:100%;height:100%;max-height:60%", 1,
     {{0,0,31,18},{0,0,61,37}}, {{0,0,31,18},{0,0,61,37}}},
    {"first border box", "width:60%;height:100%;box-sizing:border-box;border:1px solid black", 1,
     {{0,0,18,31},{0,0,37,61}}, {{1,1,17,30},{2,2,35,59}}},
    {"first content box", "width:60%;height:100%;box-sizing:content-box;border:1px solid black", 1,
     {{0,0,20,33},{0,0,41,65}}, {{1,1,19,32},{2,2,39,63}}},
    {"border box min width", "width:60%;height:100%;min-width:60%;box-sizing:border-box;border:1px solid black", 1,
     {{0,0,18,31},{0,0,37,61}}, {{1,1,17,30},{2,2,35,59}}},
    {"border box max width", "width:100%;height:100%;max-width:60%;box-sizing:border-box;border:1px solid black", 1,
     {{0,0,18,31},{0,0,37,61}}, {{1,1,17,30},{2,2,35,59}}},
    {"border box min height", "width:100%;height:60%;min-height:60%;box-sizing:border-box;border:1px solid black", 1,
     {{0,0,31,18},{0,0,61,37}}, {{1,1,30,17},{2,2,59,35}}},
    {"border box max height", "width:100%;height:100%;max-height:60%;box-sizing:border-box;border:1px solid black", 1,
     {{0,0,31,18},{0,0,61,37}}, {{1,1,30,17},{2,2,59,35}}},
    {"later min width", "width:60%;height:100%;min-width:60%", 2,
     {{35,35,53,65},{69,69,106,130}}, {{35,35,53,65},{69,69,106,130}}},
    {"later max width", "width:100%;height:100%;max-width:60%", 2,
     {{35,35,53,65},{69,69,106,130}}, {{35,35,53,65},{69,69,106,130}}},
    {"later min height", "width:100%;height:60%;min-height:60%", 2,
     {{35,35,65,53},{69,69,130,106}}, {{35,35,65,53},{69,69,130,106}}},
    {"later max height", "width:100%;height:100%;max-height:60%", 2,
     {{35,35,65,53},{69,69,130,106}}, {{35,35,65,53},{69,69,130,106}}},
    {"later border box", "width:60%;height:100%;box-sizing:border-box;border:1px solid black", 2,
     {{35,35,53,65},{69,69,106,130}}, {{36,36,52,64},{71,71,104,128}}},
    {"later content box", "width:60%;height:100%;box-sizing:content-box;border:1px solid black", 2,
     {{35,35,55,67},{69,69,110,134}}, {{36,36,54,66},{71,71,108,132}}},
};

static void check_constraint(const constraint_case *test) {
    char html[768];
    int length = snprintf(html, sizeof html,
        "<!doctype html><style>body{margin:0;background:white}"
        "#g{display:grid;width:65px;height:65px;grid-template-columns:1fr 1fr;"
        "grid-template-rows:1fr 1fr;gap:4px}"
        "#a{display:block;grid-column:%d;grid-row:%d;justify-self:start;"
        "align-self:start;background:green;%s}"
        "#b{width:100%%;height:100%%;background:blue}</style>"
        "<div id=g><a id=a href=target><div id=b></div></a></div>",
        test->position, test->position, test->style);
    assert(length > 0 && (size_t)length < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)length));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, 100 * z) && !sb_view_layout(view, 150 * z));
        const int *a = test->item[z - 1], *b = test->child[z - 1];
        const sb_command *item = fill(view, 0x008000), *child = fill(view, 0x0000ff);
        assert(item->x == a[0] && item->y == a[1]);
        assert(item->x + item->w == a[2] && item->y + item->h == a[3]);
        assert(child->x == b[0] && child->y == b[1]);
        assert(child->x + child->w == b[2] && child->y + child->h == b[3]);
        int x = (b[0] + b[2]) / 2, y = (b[1] + b[3]) / 2;
        size_t link = sb_view_link_at(view, x, y);
        assert(link && !strcmp(sb_view_link_href(view, link), "target"));
    }
    sb_view_destroy(view);
    printf("%s: geometry and hit at both zooms\n", test->name);
}

int main(int argc, char **argv) {
    const case_data cases[] = {
        {"first center 60%", "1fr 1fr 1fr", "1fr 1fr 1fr", "1 / 2", "1 / 2", "center", 0, 60, 60,
         {{4,4,17,17}, {9,9,35,35}}},
        {"later width 50%", "1fr 1fr 1fr", "1fr 1fr 1fr", "2 / 3", "2 / 3", "start", 0, 50, 100,
         {{22,22,32,43}, {43,43,65,87}}},
        {"later height 50%", "1fr 1fr 1fr", "1fr 1fr 1fr", "2 / 3", "2 / 3", "end", 0, 100, 50,
         {{22,33,43,43}, {43,65,87,87}}},
        {"first span center 50%", "1fr 1fr 1fr", "1fr 1fr 1fr", "1 / 3", "1 / 3", "center", 0, 50, 50,
         {{11,11,32,32}, {22,22,65,65}}},
        {"later span end 50%", "1fr 1fr 1fr", "1fr 1fr 1fr", "2 / 4", "2 / 4", "end", 0, 50, 50,
         {{43,43,65,65}, {87,87,130,130}}},
        {"two tracks first width 60%", "1fr 1fr", "1fr 1fr", "1", "1", "start", 4, 60, 100,
         {{0,0,18,31}, {0,0,37,61}}},
        {"two tracks first height 60%", "1fr 1fr", "1fr 1fr", "1", "1", "start", 4, 100, 60,
         {{0,0,31,18}, {0,0,61,37}}},
        {"two tracks later width 60%", "1fr 1fr", "1fr 1fr", "2", "2", "start", 4, 60, 100,
         {{35,35,53,65}, {69,69,106,130}}},
        {"two tracks later height 60%", "1fr 1fr", "1fr 1fr", "2", "2", "start", 4, 100, 60,
         {{35,35,65,53}, {69,69,130,106}}},
    };
    size_t count = sizeof cases / sizeof cases[0];
    if (argc == 3 && !strcmp(argv[1], "constraints")) {
        char *end = NULL;
        long index = strtol(argv[2], &end, 10);
        assert(end && !*end && index >= 0 && (size_t)index < sizeof constraints / sizeof constraints[0]);
        check_constraint(&constraints[index]);
    } else if (argc == 2) {
        char *end = NULL;
        long index = strtol(argv[1], &end, 10);
        assert(end && !*end && index >= 0 && (size_t)index < count);
        check(&cases[index], 65, 65);
    } else {
        assert(argc == 1);
        /* The last two tracks straddle a rounding tie. A 79px axis at
         * 100% zoom starts the centered box at 39.5px. In the 65px
         * control with gaps at 200%, the origin stays below 66.5px. */
        const case_data centered = {"center half of later span", "1fr 1fr 1fr", "1fr 1fr 1fr",
            "2 / 4", "2 / 4", "center", 0, 50, 50, {{50,40,83,66}, {100,79,167,132}}};
        const case_data gapped = {"center half of gapped span", "1fr 1fr 1fr", "1fr 1fr 1fr",
            "2 / 4", "2 / 4", "center", 3, 50, 50, {{33,33,54,54}, {66,66,109,109}}};
        check(&centered, 100, 79);
        check(&gapped, 65, 65);
        for (size_t i = 0; i < count; ++i) check(&cases[i], 65, 65);
        for (size_t i = 0; i < sizeof constraints / sizeof constraints[0]; ++i)
            check_constraint(&constraints[i]);
    }
    return 0;
}
