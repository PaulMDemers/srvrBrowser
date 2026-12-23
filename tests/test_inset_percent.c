#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *page(const char *html, int width) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, width));
    return v;
}
static size_t node_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}
static const sb_command *fill(const sb_view *v, const char *id) {
    size_t node = node_id(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_FILL && v->layout.commands[i].node == node)
            return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void relative_offsets(void) {
    static const char *parents[] = {
        "", "height:81px", "display:flex", "height:81px;display:flex",
        "display:grid;grid-template-columns:80px;grid-template-rows:21px",
        "display:grid;height:90px;grid-template-columns:40px"
    };
    static const char *offsets[] = {
        "top:50%;left:50%", "bottom:50%;right:50%", "top:50%;bottom:5px"
    };
    static const int expected[][3][2] = {
        {{61, 10}, {-40, 10}, {10, 5}},
        {{61, 51}, {-40, -30}, {10, 51}},
        {{61, 10}, {-40, 10}, {10, 5}},
        {{61, 51}, {-40, -30}, {10, 51}},
        {{50, 21}, {-30, 0}, {10, 21}},
        {{30, 28}, {-10, -7}, {10, 28}}
    };
    for (size_t i = 0; i < sizeof parents / sizeof *parents; ++i) {
        for (size_t j = 0; j < sizeof offsets / sizeof *offsets; ++j) {
            char html[512];
            int n = snprintf(html, sizeof html,
                "<div style='position:relative;width:101px;padding:10px;%s'>"
                "<div id=a style='position:relative;width:10px;height:10px;background:red;%s'></div>"
                "<div style='height:30px'></div></div>", parents[i], offsets[j]);
            assert(n > 0 && (size_t)n < sizeof html);
            sb_view *v = page(html, 150);
            const sb_command *c = fill(v, "a");
            if (c->x != expected[i][j][0] || c->y != expected[i][j][1])
                fprintf(stderr, "relative inset %zu,%zu: got %d,%d expected %d,%d\n", i, j,
                        c->x, c->y, expected[i][j][0], expected[i][j][1]);
            assert(c->x == expected[i][j][0] && c->y == expected[i][j][1] &&
                   c->w == 10 && c->h == 10);
            sb_view_destroy(v);
        }
    }
}
/* Center after combining fractional inset and margins, before snapping. */
static void fractional_auto_margins(void) {
    const char *html = "<div style='position:relative;width:103px;height:55px'>"
        "<div id=a style='position:absolute;width:21px;height:13px;"
        "inset:0 50% 50% 0;margin:auto;background:red'></div></div>";
    sb_view *v = page(html, 150);
    const sb_command *c = fill(v, "a");
    assert(c->x == 15 && c->y == 7 && c->w == 21 && c->h == 13);
    sb_view_destroy(v);
}
static void nested(void) {
    const char *html = "<div style='width:100px;height:100px'>"
        "<div id=outer style='position:relative;left:50%;top:50%;width:40px;height:40px;background:red'>"
        "<div id=inner style='position:relative;left:50%;top:50%;width:10px;height:10px;background:blue'>"
        "</div></div></div>";
    sb_view *v = page(html, 150);
    assert(fill(v, "outer")->x == 50 && fill(v, "outer")->y == 50);
    assert(fill(v, "inner")->x == 70 && fill(v, "inner")->y == 70);
    sb_view_destroy(v);
}
static void rollback(void) {
    const char *html = "<div style='width:100%;height:30px'>"
        "<div id=a style='position:relative;left:1000%;width:10px;height:10px;background:red'></div>"
        "</div>";
    sb_view *v = page(html, 100);
    assert(fill(v, "a")->x == 1000);
    size_t used = v->used, count = v->layout.count;
    sb_command *commands = v->layout.commands;
    uint64_t reflows = v->reflows;
    assert(sb_view_layout(v, INT_MAX) == -1);
    assert(v->layout.commands == commands && v->layout.count == count && v->layout.width == 100 &&
           v->used == used && v->reflows == reflows && fill(v, "a")->x == 1000);
    sb_view_destroy(v);
}
int main(void) {
    relative_offsets();
    fractional_auto_margins();
    nested();
    rollback();
    puts("percentage inset geometry passed");
    return 0;
}
