#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *page(const char *html) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 120));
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
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_FILL)
            return &v->layout.commands[i];
    assert(!"missing background");
    return NULL;
}
static void row(void) {
    const char *html = "<div id=parent style='display:flex;position:relative;width:80px;"
        "flex-wrap:wrap;gap:10px;align-content:start;background:#eeeeee'>"
        "<div id=a style='flex:0 0 30px;min-width:0;height:10px;order:2;background:red'>A</div>"
        "<div id=abs style='position:absolute;right:5px;bottom:5px;width:20px;height:10px;"
        "order:-100;background:blue'>Z</div>"
        "<div id=b style='flex:0 0 30px;min-width:0;height:10px;order:-1;background:green'>B</div>"
        "<div id=c style='flex:0 0 30px;min-width:0;height:10px;background:yellow'>C</div></div>";
    sb_view *v = page(html);
    const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c");
    const sb_command *abs = fill(v, "abs"), *parent = fill(v, "parent");
    assert(b->x == 0 && b->y == 0 && c->x == 40 && c->y == 0);
    assert(a->x == 0 && a->y == 20 && parent->h == 30);
    assert(abs->x == 55 && abs->y == 15 && abs->w == 20 && abs->h == 10);
    assert(b < abs && abs < c && c < a); /* Absolute order is treated as zero. */
    const char *text = sb_view_text(v);
    const char *first = strstr(text, "A"), *second = strstr(text, "Z");
    const char *third = strstr(text, "B"), *fourth = strstr(text, "C");
    assert(first && second && third && fourth && first < second && second < third && third < fourth);
    sb_view_destroy(v);
}
static void column(void) {
    const char *html = "<div style='display:flex;position:relative;flex-direction:column;"
        "width:40px;height:100px;justify-content:space-between;gap:10px'>"
        "<div id=a style='height:10px;background:red'></div>"
        "<div id=abs style='position:absolute;left:2px;top:20px;width:10px;height:10px;background:blue'></div>"
        "<div id=b style='height:10px;background:green'></div></div>";
    sb_view *v = page(html);
    assert(fill(v, "a")->y == 0 && fill(v, "b")->y == 90);
    assert(fill(v, "abs")->x == 2 && fill(v, "abs")->y == 20);
    sb_view_destroy(v);
}
static void reverse_space_around(void) {
    const char *html = "<div style='position:relative;display:flex;flex-direction:column-reverse;"
        "height:24px;width:100px;gap:4px;justify-content:space-around'>"
        "<div id=first style='height:8px;background:red'></div>"
        "<div id=abs style='position:absolute;width:15px;height:7px;background:blue'></div>"
        "<div id=last style='height:6px;background:green'></div></div>";
    sb_view *v = page(html);
    assert(fill(v, "first")->y == 15);
    assert(fill(v, "abs")->y == 9);
    assert(fill(v, "last")->y == 2);
    sb_view_destroy(v);
}
static void grid(void) {
    const char *html = "<div style='display:grid;position:relative;width:100px;height:80px;"
        "grid-template-columns:30px 30px;grid-template-rows:20px;gap:10px'>"
        "<div id=a style='height:10px;background:red'></div>"
        "<div id=percent style='position:absolute;left:10px;top:5px;width:50%;height:10px;background:blue'></div>"
        "<div id=b style='height:10px;background:green'></div>"
        "<div id=stretch style='position:absolute;left:10px;right:20px;top:40px;height:10px;background:yellow'></div>"
        "<div id=end style='position:absolute;right:5px;bottom:5px;width:10px;height:10px;background:black'></div></div>";
    sb_view *v = page(html);
    const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *percent = fill(v, "percent");
    const sb_command *stretch = fill(v, "stretch"), *end = fill(v, "end");
    assert(a->x == 0 && a->y == 0 && b->x == 40 && b->y == 0);
    assert(percent->x == 10 && percent->y == 5 && percent->w == 50);
    assert(stretch->x == 10 && stretch->y == 40 && stretch->w == 70);
    assert(end->x == 85 && end->y == 65 && end->w == 10 && end->h == 10);
    sb_view_destroy(v);
}
/* A positioned grid's static-position rectangle is its padding box;
 * a flex container uses its content box. The explicit left inset is
 * measured from the padding edge while the other axis remains static. */
static void static_positions(void) {
    static const struct { const char *parent, *child; int x, y; } cases[] = {
        {"display:grid;place-items:center", "", 57, 49},
        {"display:grid;place-items:end", "", 112, 96},
        {"display:flex;justify-content:center;align-items:center", "", 57, 49},
        {"display:flex;justify-content:end;align-items:end", "", 102, 86},
        {"display:flex;flex-flow:row-reverse wrap-reverse;align-items:flex-start", "", 102, 86},
        {"display:flex;flex-direction:row-reverse;justify-content:start;align-items:start", "", 12, 12},
        {"display:flex;flex-direction:column-reverse;align-items:end", "", 102, 86},
        {"display:flex;justify-content:center;align-items:center", "left:7px", 9, 49}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html,
            "<div style='position:relative;width:100px;height:80px;padding:10px;"
            "border:2px solid black;%s'><div id=abs style='position:absolute;width:10px;"
            "height:6px;background:red;%s'></div></div>", cases[i].parent, cases[i].child);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html);
        const sb_command *c = fill(v, "abs");
        if (c->x != cases[i].x || c->y != cases[i].y)
            fprintf(stderr, "static position %zu: got %d,%d expected %d,%d\n",
                    i, c->x, c->y, cases[i].x, cases[i].y);
        assert(c->x == cases[i].x && c->y == cases[i].y && c->w == 10 && c->h == 6);
        sb_view_destroy(v);
    }
}
static void empty_containers(void) {
    const char *display[] = {"flex", "grid"};
    for (size_t i = 0; i < sizeof display / sizeof *display; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html, "<div style='position:relative;display:%s;width:60px'>"
            "<div id=abs style='position:absolute;left:0;top:0;width:20px;height:30px;background:red'></div>"
            "</div><div id=next style='height:5px;background:blue'></div>", display[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html);
        assert(fill(v, "abs")->h == 30 && fill(v, "next")->y == 0);
        sb_view_destroy(v);
    }
}
static void rollback(void) {
    const char *html = "<div style='position:relative;display:flex;width:80px'>"
        "<div style='width:20px;height:20px;background:red'>A</div>"
        "<div style='position:absolute;right:0;top:0;width:10px;height:10px;background:blue'>B</div></div>";
    sb_view *v = page(html);
    assert(v->layout.count > 1);
    sb_command *old = v->layout.commands;
    size_t used = v->used, count = v->layout.count;
    uint64_t reflows = v->reflows;
    char text[64];
    assert(strlen(sb_view_text(v)) < sizeof text);
    strcpy(text, sb_view_text(v));
    v->limits.commands = count - 1;
    assert(sb_view_layout(v, 100) == -1);
    assert(v->layout.commands == old && v->layout.count == count && v->layout.width == 120 &&
           v->used == used && v->reflows == reflows && !strcmp(sb_view_text(v), text));
    sb_view_destroy(v);
}
int main(void) {
    row();
    column();
    reverse_space_around();
    grid();
    static_positions();
    empty_containers();
    rollback();
    puts("absolute flex and grid children passed");
    return 0;
}
