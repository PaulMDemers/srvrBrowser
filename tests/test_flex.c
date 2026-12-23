#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    assert(!"missing node");
    return 0;
}
static const sb_command *fill(const sb_view *v, size_t node, uint32_t color) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_FILL && c->node == node && c->color == color)
            return c;
    }
    assert(!"missing background");
    return NULL;
}
static const sb_command *link_text(const sb_view *v, size_t link) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && c->link == link && c->w && c->h)
            return c;
    }
    assert(!"missing link text");
    return NULL;
}
static void column_checks(void) {
    for (int reverse = 0; reverse < 2; ++reverse) {
        char html[640];
        snprintf(html, sizeof html, "<div style='display:flex;flex-direction:%s;width:80px;gap:5px'>"
                 "<div id=a style='height:20px;background:#aa0000'><a id=link href='#x'>A</a></div>"
                 "<div hidden style='height:20px'>H</div>"
                 "<div id=b style='height:30px;background:#00aa00'>B</div></div>",
                 reverse ? "column-reverse" : "column");
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
        const sb_command *a = fill(v, by_id(v, "a"), 0xaa0000);
        const sb_command *b = fill(v, by_id(v, "b"), 0x00aa00);
        assert(a->x == 0 && a->w == 80 && a->h == 20 && a->y == (reverse ? 35 : 0));
        assert(b->x == 0 && b->w == 80 && b->h == 30 && b->y == (reverse ? 0 : 25));
        assert(sb_view_height(v) == 55 && !strcmp(sb_view_text(v), "A\nB"));
        assert(!sb_view_select(v, 0, 3));
        size_t len; const char *selection = sb_view_selection(v, &len);
        assert(selection && len == 3 && !memcmp(selection, "A\nB", 3));
        const sb_command *link = link_text(v, by_id(v, "link"));
        assert(sb_view_link_at(v, link->x, link->y) == by_id(v, "link"));
        assert(!sb_view_layout(v, 200) && !sb_view_set_zoom(v, 200));
        a = fill(v, by_id(v, "a"), 0xaa0000);
        assert(a->w == 160 && a->h == 40 && a->y == (reverse ? 70 : 0));
        link = link_text(v, by_id(v, "link"));
        assert(sb_view_link_at(v, link->x, link->y) == by_id(v, "link"));
        sb_view_destroy(v);
    }
    const char *values[] = {"start", "end", "center", "space-between", "space-around", "space-evenly"};
    const int ys[][3] = {{0,15,30}, {60,75,90}, {30,45,60}, {0,45,90}, {10,45,80}, {15,45,75}};
    for (size_t k = 0; k < 6; ++k) {
        char html[640];
        snprintf(html, sizeof html, "<div style='display:flex;flex-direction:column;width:50px;height:100px;"
                 "gap:5px;justify-content:%s'><div id=a style='height:10px;background:#aa0000'></div>"
                 "<div id=b style='height:10px;background:#00aa00'></div>"
                 "<div id=c style='height:10px;background:#0000aa'></div></div>", values[k]);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
        assert(fill(v, by_id(v, "a"), 0xaa0000)->y == ys[k][0]);
        assert(fill(v, by_id(v, "b"), 0x00aa00)->y == ys[k][1]);
        assert(fill(v, by_id(v, "c"), 0x0000aa)->y == ys[k][2]);
        sb_view_destroy(v);
    }
    const char *cross[] = {"start", "center", "end"};
    const int x[] = {5,25,45};
    for (size_t k = 0; k < 3; ++k) {
        char html[512];
        snprintf(html, sizeof html, "<div style='display:flex;flex-direction:column;width:80px;align-items:%s'>"
                 "<div id=a style='width:20px;height:20px;margin-left:5px;margin-right:15px;"
                 "background:#aa0000'></div></div>", cross[k]);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
        assert(fill(v, by_id(v, "a"), 0xaa0000)->x == x[k]);
        sb_view_destroy(v);
    }
    const char *self = "<div style='display:flex;flex-direction:column;width:80px;align-items:end'>"
                       "<div id=a style='width:20px;height:20px;align-self:center;background:#aa0000'></div>"
                       "<div id=b style='height:20px;margin-left:5px;margin-right:15px;"
                       "align-self:stretch;background:#00aa00'></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, self, strlen(self)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->x == 30);
    assert(fill(v, by_id(v, "b"), 0x00aa00)->x == 5 && fill(v, by_id(v, "b"), 0x00aa00)->w == 60);
    sb_view_destroy(v);
    const char *auto_margins = "<div style='display:flex;flex-direction:column;width:80px;height:100px;"
                               "gap:5px;align-items:end;justify-content:end'>"
                               "<div id=a style='width:20px;height:20px;margin-top:auto;margin-left:auto;"
                               "margin-right:auto;align-self:start;background:#aa0000'></div>"
                               "<div id=b style='width:20px;height:20px;background:#00aa00'></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, auto_margins, strlen(auto_margins)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->x == 30 && fill(v, by_id(v, "a"), 0xaa0000)->y == 55);
    assert(fill(v, by_id(v, "b"), 0x00aa00)->x == 60 && fill(v, by_id(v, "b"), 0x00aa00)->y == 80);
    sb_view_destroy(v);
    const char *grow = "<div style='display:flex;flex-direction:column;width:50px;height:100px;gap:10px'>"
                       "<div id=a style='flex:1;background:#aa0000'></div>"
                       "<div id=b style='flex:2;background:#00aa00'></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, grow, strlen(grow)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->y == 0 && fill(v, by_id(v, "a"), 0xaa0000)->h == 30);
    assert(fill(v, by_id(v, "b"), 0x00aa00)->y == 40 && fill(v, by_id(v, "b"), 0x00aa00)->h == 60);
    sb_view_destroy(v);
    /* A zero flex basis overrides an explicit height. An auto basis
     * retains the declared height before distributing positive space. */
    const char *mixed = "<div style='display:flex;flex-direction:column;height:90px'>"
                        "<div id=a style='flex:1;height:50px;background:#aa0000'></div>"
                        "<div id=b style='flex:1 0 auto;height:30px;background:#00aa00'></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, mixed, strlen(mixed)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->h == 30);
    assert(fill(v, by_id(v, "b"), 0x00aa00)->y == 30 && fill(v, by_id(v, "b"), 0x00aa00)->h == 60);
    sb_view_destroy(v);
    const char *reverse_justify[] = {"flex-start", "flex-end", "start", "end"};
    const int reverse_y[][2] = {{80,55}, {25,0}, {25,0}, {80,55}};
    for (size_t k = 0; k < 4; ++k) {
        char html[512];
        snprintf(html, sizeof html, "<div style='display:flex;flex-direction:column-reverse;width:50px;"
                 "height:100px;gap:5px;justify-content:%s'><div id=a style='height:20px;background:#aa0000'></div>"
                 "<div id=b style='height:20px;background:#00aa00'></div></div>", reverse_justify[k]);
        v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
        assert(fill(v, by_id(v, "a"), 0xaa0000)->y == reverse_y[k][0]);
        assert(fill(v, by_id(v, "b"), 0x00aa00)->y == reverse_y[k][1]);
        sb_view_destroy(v);
    }
    const char *overflow = "<div style='display:flex;flex-direction:column-reverse;width:50px;height:55px'>"
                           "<div id=a style='flex:none;height:80px;background:#aa0000'></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, overflow, strlen(overflow)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->y == -25);
    sb_view_destroy(v);
}
static void reversed_and_wrapped(void) {
    const char *justify[] = {"start", "end", "flex-start", "flex-end", "center"};
    const int xs[][3] = {{50,25,0}, {80,55,30}, {80,55,30}, {50,25,0}, {65,40,15}};
    for (size_t k = 0; k < sizeof(justify) / sizeof(justify[0]); ++k) {
        char html[768];
        snprintf(html, sizeof html, "<div style='display:flex;width:100px;gap:5px;"
                 "flex-direction:row-reverse;justify-content:%s'>"
                 "<div id=a style='width:20px;background:#aa0000'><a id=link href='#x'>A</a></div>"
                 "<div hidden style='width:20px'>H</div>"
                 "<div id=b style='width:20px;background:#00aa00'>B</div>"
                 "<div id=c style='width:20px;background:#0000aa'>C</div></div>", justify[k]);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
        assert(fill(v, by_id(v, "a"), 0xaa0000)->x == xs[k][0]);
        assert(fill(v, by_id(v, "b"), 0x00aa00)->x == xs[k][1]);
        assert(fill(v, by_id(v, "c"), 0x0000aa)->x == xs[k][2]);
        const char *text = sb_view_text(v);
        assert(!strcmp(text, "A\nB\nC") && !sb_view_select(v, 0, strlen(text)));
        size_t len; const char *selected = sb_view_selection(v, &len);
        assert(selected && len == strlen(text) && !memcmp(selected, text, len));
        const sb_command *link = link_text(v, by_id(v, "link"));
        assert(sb_view_link_at(v, link->x, link->y) == by_id(v, "link"));
        assert(!sb_view_layout(v, 200) && !sb_view_set_zoom(v, 200));
        assert(fill(v, by_id(v, "a"), 0xaa0000)->x == 2 * xs[k][0]);
        link = link_text(v, by_id(v, "link"));
        assert(sb_view_link_at(v, link->x, link->y) == by_id(v, "link"));
        sb_view_destroy(v);
    }
    const char *wrap[] = {"wrap", "wrap-reverse"};
    for (size_t k = 0; k < 2; ++k) {
        char html[768];
        snprintf(html, sizeof html, "<div style='display:flex;width:55px;gap:5px;flex-wrap:%s'>"
                 "<div id=a style='width:20px;height:20px;background:#aa0000'>A</div>"
                 "<div id=b style='width:20px;height:20px;background:#00aa00'>B</div>"
                 "<div id=c style='width:20px;height:20px;background:#0000aa'>C</div>"
                 "<div id=d style='width:20px;height:20px;background:#aaaa00'>D</div></div>", wrap[k]);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
        assert(fill(v, by_id(v, "a"), 0xaa0000)->x == 0 && fill(v, by_id(v, "b"), 0x00aa00)->x == 25);
        assert(fill(v, by_id(v, "a"), 0xaa0000)->y == (k ? 25 : 0));
        assert(fill(v, by_id(v, "c"), 0x0000aa)->y == (k ? 0 : 25));
        assert(sb_view_height(v) == 45 && !strcmp(sb_view_text(v), "A\nB\nC\nD"));
        sb_view_destroy(v);
    }
    const char *content[] = {"start", "end", "center", "space-between", "space-around", "space-evenly", "stretch"};
    const int ys[][2] = {{0,25}, {48,73}, {24,49}, {0,73}, {12,61}, {16,57}, {0,49}};
    for (size_t k = 0; k < sizeof(content) / sizeof(content[0]); ++k) {
        char html[768];
        snprintf(html, sizeof html, "<div style='display:flex;width:55px;height:93px;gap:5px;"
                 "flex-wrap:wrap;align-content:%s'><div id=a style='width:20px;height:20px;background:#aa0000'>A</div>"
                 "<div style='width:20px;height:20px'>B</div><div id=c style='width:20px;height:20px;"
                 "background:#0000aa'>C</div><div style='width:20px;height:20px'>D</div></div>", content[k]);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
        assert(fill(v, by_id(v, "a"), 0xaa0000)->y == ys[k][0]);
        assert(fill(v, by_id(v, "c"), 0x0000aa)->y == ys[k][1]);
        sb_view_destroy(v);
    }
    const char *stretched = "<div style='display:flex;width:55px;height:95px;gap:5px;flex-wrap:wrap;"
                            "align-content:stretch'><div id=a style='width:20px;background:#aa0000'></div>"
                            "<div style='width:20px'></div><div id=c style='width:20px;background:#0000aa'></div>"
                            "<div style='width:20px'></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, stretched, strlen(stretched)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->y == 0 && fill(v, by_id(v, "a"), 0xaa0000)->h == 45);
    assert(fill(v, by_id(v, "c"), 0x0000aa)->y == 50 && fill(v, by_id(v, "c"), 0x0000aa)->h == 45);
    sb_view_destroy(v);
    const char *growth = "<div style='display:flex;width:55px;gap:5px;flex-wrap:wrap'>"
                         "<div id=a style='flex:1 0 auto;width:20px;height:20px;background:#aa0000'>A</div>"
                         "<div id=b style='flex:1 0 auto;width:20px;height:20px;background:#00aa00'>B</div>"
                         "<div id=c style='flex:1 0 auto;width:20px;height:20px;background:#0000aa'>C</div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, growth, strlen(growth)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->w == 25);
    assert(fill(v, by_id(v, "b"), 0x00aa00)->x == 30 && fill(v, by_id(v, "b"), 0x00aa00)->w == 25);
    assert(fill(v, by_id(v, "c"), 0x0000aa)->y == 25 && fill(v, by_id(v, "c"), 0x0000aa)->w == 55);
    sb_view_destroy(v);
    const char *margins[] = {"margin-right:auto", "margin-left:auto"};
    const int margin_x[][2] = {{25,0}, {80,0}};
    for (size_t k = 0; k < 2; ++k) {
        char html[512];
        snprintf(html, sizeof html, "<div style='display:flex;width:100px;gap:5px;flex-direction:row-reverse'>"
                 "<div id=a style='width:20px;height:20px;background:#aa0000;%s'>A</div>"
                 "<div id=b style='width:20px;height:20px;background:#00aa00'>B</div></div>", margins[k]);
        v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
        assert(fill(v, by_id(v, "a"), 0xaa0000)->x == margin_x[k][0]);
        assert(fill(v, by_id(v, "b"), 0x00aa00)->x == margin_x[k][1]);
        sb_view_destroy(v);
    }
    const char *overflow = "<div style='display:flex;width:55px;flex-direction:row-reverse;"
                           "flex-wrap:wrap;justify-content:flex-start'><div id=a "
                           "style='flex:none;width:80px;height:20px;background:#aa0000'>A</div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, overflow, strlen(overflow)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->x == -25);
    sb_view_destroy(v);
}
static void cross_alignment_checks(void) {
    const char *values[] = {"start", "center", "end"};
    const int expected[] = {5, 35, 65};
    for (size_t k = 0; k < 3; ++k) {
        char html[512];
        snprintf(html, sizeof html, "<div style='display:flex;width:100px;height:100px;align-items:%s'>"
                 "<div id=a style='width:40px;height:20px;margin-top:5px;margin-bottom:15px;"
                 "background:#aa0000;overflow:hidden'><a id=link href='#x'>X</a></div></div>", values[k]);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 120));
        const sb_command *box = fill(v, by_id(v, "a"), 0xaa0000);
        const sb_command *link = link_text(v, by_id(v, "link"));
        assert(box->y == expected[k] && box->h == 20 && link->y == expected[k]);
        assert(sb_view_link_at(v, link->x, link->y) == by_id(v, "link"));
        sb_view_destroy(v);
    }
    const char *html = "<div style='display:flex;width:100px;height:80px;align-items:end'>"
                       "<div id=a style='width:10px;height:20px;margin-top:auto;background:#aa0000'></div>"
                       "<div id=b style='width:10px;height:20px;margin-bottom:auto;background:#00aa00'></div>"
                       "<div id=c style='width:10px;height:20px;margin-top:auto;margin-bottom:auto;"
                       "align-self:start;background:#0000aa'></div>"
                       "<div id=d style='width:10px;height:20px;align-self:center;background:#aaaa00'></div>"
                       "<div id=e style='width:10px;align-self:stretch;background:#00aaaa'></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->y == 60);
    assert(fill(v, by_id(v, "b"), 0x00aa00)->y == 0);
    assert(fill(v, by_id(v, "c"), 0x0000aa)->y == 30);
    assert(fill(v, by_id(v, "d"), 0xaaaa00)->y == 30);
    assert(fill(v, by_id(v, "e"), 0x00aaaa)->h == 80);
    sb_view_destroy(v);
    html = "<div style='display:flex;width:40px;height:10px;align-items:center'>"
           "<div id=a style='width:20px;height:20px;background:#aa0000'></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->y == -5);
    sb_view_destroy(v);
    html = "<div style='display:flex;width:60px;height:80px;align-items:center'>"
           "<div id=a style='width:40px;height:20px;background:#aa0000;overflow:hidden'>"
           "<div style='position:relative;top:2px'><a id=link href='#x'>X</a></div></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->y == 30);
    const sb_command *link = link_text(v, by_id(v, "link"));
    assert(link->y == 32 && sb_view_link_at(v, link->x, link->y) == by_id(v, "link"));
    sb_view_destroy(v);
}
static void main_auto_margins(void) {
    /* 130px minus three 20px items and two 5px gaps leaves 20px for
     * each of three auto margins. The hidden item contributes none. */
    const char *html = "<style>div{display:flex;gap:5px;justify-content:end}"
                       "a{width:20px;background:blue}#a{margin-right:auto}"
                       "#b{margin:0 auto}#grow{flex:1}#tail{margin-left:auto}</style>"
                       "<div><a id=a>A</a><span hidden style='margin:auto'></span>"
                       "<a id=b href='#x'>B</a><a id=c>C</a></div>"
                       "<div><a id=grow>G</a><a id=tail>T</a></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 130));
    size_t b = by_id(v, "b");
    assert(fill(v, by_id(v, "a"), 0xff)->x == 0);
    assert(fill(v, b, 0xff)->x == 65 && fill(v, by_id(v, "c"), 0xff)->x == 110);
    assert(sb_view_link_at(v, 65, 1) == b && !sb_view_link_at(v, 64, 1));
    assert(fill(v, by_id(v, "grow"), 0xff)->w == 105);
    assert(fill(v, by_id(v, "tail"), 0xff)->x == 110);
    assert(!sb_view_layout(v, 131));
    assert(fill(v, b, 0xff)->x == 66 && fill(v, by_id(v, "c"), 0xff)->x == 111);
    assert(!sb_view_layout(v, 60));
    /* No room for auto margins. The items absorb the 10px deficit as 3, 4, 3. */
    assert(fill(v, b, 0xff)->x == 22 && fill(v, b, 0xff)->w == 16);
    assert(fill(v, by_id(v, "c"), 0xff)->x == 43 && fill(v, by_id(v, "c"), 0xff)->w == 17);
    sb_view_destroy(v);
}

static void justify_checks(void) {
    const char *values[] = {"start", "end", "center", "space-between", "space-around", "space-evenly"};
    const int positions[][3] = {{0,15,30}, {60,75,90}, {30,45,60},
                                {0,45,90}, {10,45,80}, {15,45,75}};
    for (size_t k = 0; k < sizeof(values) / sizeof(values[0]); ++k) {
        char html[768];
        snprintf(html, sizeof html, "<div style='display:flex;width:100px;gap:5px;justify-content:%s'>"
                 "<div id=a style='width:10px;background:#aa0000'><a id=link href='#x'>A</a></div>"
                 "<div hidden style='width:10px'></div>"
                 "<div id=b style='width:10px;background:#00aa00'>B</div>"
                 "<div id=c style='width:10px;background:#0000aa'>C</div></div>", values[k]);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 150));
        assert(fill(v, by_id(v, "a"), 0xaa0000)->x == positions[k][0]);
        assert(fill(v, by_id(v, "b"), 0x00aa00)->x == positions[k][1]);
        assert(fill(v, by_id(v, "c"), 0x0000aa)->x == positions[k][2]);
        const sb_command *link = link_text(v, by_id(v, "link"));
        assert(sb_view_link_at(v, link->x, link->y) == by_id(v, "link"));
        if (k == 4) {
            assert(!sb_view_set_zoom(v, 150));
            assert(fill(v, by_id(v, "a"), 0xaa0000)->x == 15);
            assert(fill(v, by_id(v, "b"), 0x00aa00)->x == 68);
            assert(fill(v, by_id(v, "c"), 0x0000aa)->x == 120);
            link = link_text(v, by_id(v, "link"));
            assert(sb_view_link_at(v, link->x, link->y) == by_id(v, "link"));
        }
        sb_view_destroy(v);
    }
    const char *single[] = {"space-between", "space-around", "space-evenly"};
    for (size_t k = 0; k < 3; ++k) {
        char html[256];
        snprintf(html, sizeof html, "<div style='display:flex;width:100px;justify-content:%s'>"
                 "<div id=a style='width:11px;background:#aa0000'>A</div></div>", single[k]);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 150));
        assert(fill(v, by_id(v, "a"), 0xaa0000)->x == (k ? 45 : 0));
        sb_view_destroy(v);
    }
    const char *overflow = "<div style='display:flex;width:20px;gap:5px;justify-content:end'>"
                           "<div id=a style='flex:none;width:15px;background:#aa0000'>A</div>"
                           "<div id=b style='flex:none;width:15px;background:#00aa00'>B</div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, overflow, strlen(overflow)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->x == -15 && fill(v, by_id(v, "b"), 0x00aa00)->x == 5);
    sb_view_destroy(v);
    const char *growth = "<div style='display:flex;width:100px;justify-content:end'>"
                         "<div id=a style='flex:1;background:#aa0000'>A</div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, growth, strlen(growth)) && !sb_view_layout(v, 150));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->x == 0 && fill(v, by_id(v, "a"), 0xaa0000)->w == 100);
    sb_view_destroy(v);
}
static void asymmetric_padding_check(void) {
    const char *html = "<div style='display:flex;box-sizing:border-box;width:100px;"
        "height:50px;padding:2px 5px 7px 11px;border:1px solid #000000'>"
        "<div id=item style='flex:1;box-sizing:border-box;padding:3px 4px 8px 6px;"
        "border:1px solid #000000;background-color:#abcdef'>x</div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    const sb_command *c;
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    c = fill(v, by_id(v, "item"), 0xabcdef);
    assert(c->x == 12 && c->y == 3 && c->w == 82 && c->h == 39);
    sb_view_destroy(v);
    html = "<div style='display:flex;width:100px'><div id=item "
           "style='padding:10% 0;background-color:#abcdef'>x</div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    c = fill(v, by_id(v, "item"), 0xabcdef);
    assert(c->h == 40);
    sb_view_destroy(v);
}
int main(void) {
    column_checks();
    reversed_and_wrapped();
    cross_alignment_checks();
    main_auto_margins();
    justify_checks();
    asymmetric_padding_check();
    const char *html =
        "<style>"
        "#row {display:flex; gap:10px; padding:10px; border:2px solid #010101}"
        "#a {flex:1; padding:2px; border:1px solid #111111; margin:1px; background-color:#aaaaaa}"
        "#b {flex:2; padding:2px; border:1px solid #222222; margin:1px; background-color:#bbbbbb}"
        "#fixed {width:30px; background-color:#cccccc}"
        "#hidden {display:none}"
        "@media (max-width:200px) {#row {display:block}}"
        "</style>"
        "<div id=row> \n <div id=a><a id=first href='#one'>A one two three four five</a></div>"
        " \n <div id=hidden>hidden</div>"
        "<div id=b><a id=second href='#two'>B</a><br>b2<br>b3</div>"
        "<div id=fixed>F</div></div><p id=after>After</p>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    size_t row, a, b, fixed, first, second, after;
    const sb_command *fa, *fb, *ff, *ca, *cb;
    unsigned parses, reflows;
    sb_command *old_commands;
    size_t old_used;
    sb_limits limits;
    int h;
    const char *text, *ta, *tb, *tf, *te;
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 300));
    row = by_id(v, "row");
    a = by_id(v, "a");
    b = by_id(v, "b");
    fixed = by_id(v, "fixed");
    after = by_id(v, "after");
    first = by_id(v, "first");
    second = by_id(v, "second");
    assert(v->doc.nodes[row].style.flex_row && v->doc.nodes[row].style.display == SB_BLOCK);
    assert(v->doc.nodes[a].style.flex == SB_FLEX_ONE && v->doc.nodes[b].style.flex == 2 * SB_FLEX_ONE);
    fa = fill(v, a, 0xaaaaaa);
    fb = fill(v, b, 0xbbbbbb);
    ff = fill(v, fixed, 0xcccccc);
    /* 276px content, less 20px gaps, 16px flex-item edges/margins and 30px
     * fixed sibling = 210px, distributed as 70px and 140px content. */
    assert(fa->x == 13 && fa->w == 76);
    assert(fb->x == 101 && fb->w == 146);
    assert(ff->x == 258 && ff->w == 30);
    assert(fa->y == fb->y && ff->y == 12);
    assert(fb->h >= 3 * 20 + 6);
    assert(fa->h == fb->h); /* Both auto-height items stretch to the row height. */
    assert(v->layout.target_y[after] >= fb->y + fb->h + 1);
    ca = link_text(v, first);
    cb = link_text(v, second);
    assert(sb_view_link_at(v, ca->x, ca->y) == first);
    assert(sb_view_link_at(v, cb->x, cb->y) == second);
    {
        int wrapped = 0;
        for (size_t i = 0; i < v->layout.count; i++) {
            const sb_command *c = &v->layout.commands[i];
            if (c->op == SB_TEXT && c->link == first && c->y > ca->y)
                wrapped = 1;
        }
        assert(wrapped);
    }
    assert(sb_view_focus_next(v, 0) == first && sb_view_focus_next(v, 0) == second);
    text = sb_view_text(v);
    ta = strstr(text, "A one");
    tb = strstr(text, "B");
    tf = strstr(text, "F");
    te = strstr(text, "After");
    assert(ta && tb && tf && te && ta < tb && tb < tf && tf < te && !strstr(text, "hidden"));
    assert(sb_view_find(v, "two three", 0) == 1);
    parses = v->parses;
    /* At 150%, padding, borders, margins, gap and fixed width scale
     * independently; the remaining content still follows 1:2 weights. */
    assert(!sb_view_layout(v, 450) && !sb_view_set_zoom(v, 150));
    fa = fill(v, a, 0xaaaaaa);
    fb = fill(v, b, 0xbbbbbb);
    ff = fill(v, fixed, 0xcccccc);
    assert(fa->x == 20 && fb->x == fa->x + fa->w + 19);
    assert(ff->x == fb->x + fb->w + 17 && ff->w == 45);
    assert((fa->w - 10) + (fb->w - 10) == 311);
    assert((fb->w - 10) >= 2 * (fa->w - 10) - 2 && (fb->w - 10) <= 2 * (fa->w - 10) + 2);
    assert(!sb_view_set_zoom(v, 100));
    assert(!sb_view_layout(v, 200));
    assert(!v->doc.nodes[row].style.flex_row);
    fa = fill(v, a, 0xaaaaaa);
    fb = fill(v, b, 0xbbbbbb);
    ff = fill(v, fixed, 0xcccccc);
    assert(fb->y >= fa->y + fa->h && ff->y >= fb->y + fb->h);
    assert(v->parses == parses);
    assert(!sb_view_layout(v, 300) && v->doc.nodes[row].style.flex_row);
    assert(!sb_view_set_zoom(v, 150) && !v->doc.nodes[row].style.flex_row);
    assert(!sb_view_set_zoom(v, 100) && v->doc.nodes[row].style.flex_row);
    assert(v->parses == parses);
    old_commands = v->layout.commands;
    old_used = v->used;
    h = v->layout.height;
    reflows = v->reflows;
    limits = v->limits;
    v->limits.commands = 0;
    assert(sb_view_layout(v, 240) == -1);
    assert(v->layout.commands == old_commands && v->layout.width == 300 && v->layout.height == h);
    assert(v->used == old_used && v->reflows == reflows && v->doc.nodes[row].style.flex_row);
    v->limits = limits;
    assert(!sb_view_layout(v, 240));
    assert(v->parses == parses);
    sb_view_destroy(v);
    {
        const char *fallback =
            "<div style='display:flex'>nonwhite"
            "<div id=x style='flex:1;width:20px;background-color:#123456'>X</div>"
            "<div id=y style='flex:2;width:20px;background-color:#654321'>Y</div></div>";
        const char *auto_item =
            "<div style='display:flex'>"
            "<div id=x style='background-color:#123456'>X</div>"
            "<div id=y style='width:20px;background-color:#654321'>Y</div></div>";
        size_t x, y;
        v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, fallback, strlen(fallback)) && !sb_view_layout(v, 100));
        x = by_id(v, "x");
        y = by_id(v, "y");
        fa = fill(v, x, 0x123456);
        fb = fill(v, y, 0x654321);
        assert(fa->y >= 20 && fb->y >= fa->y + fa->h);
        text = sb_view_text(v);
        ta = strstr(text, "nonwhite");
        tb = strstr(text, "X");
        tf = strstr(text, "Y");
        assert(ta && tb && tf && ta < tb && tb < tf);
        assert(!sb_view_load_html(v, auto_item, strlen(auto_item)));
        x = by_id(v, "x");
        y = by_id(v, "y");
        fa = fill(v, x, 0x123456);
        fb = fill(v, y, 0x654321);
        assert(fa->x == 0 && fa->w == 5 && fb->x == 5 && fb->w == 20 && fb->y == fa->y);
        sb_view_destroy(v);
    }
    {
        const char *tight = "<div style='display:flex; gap:40px'>"
                            "<div id=x style='flex:1;background-color:#123456'>X</div>"
                            "<div id=y style='flex:2;background-color:#654321'>Y</div></div>";
        size_t x, y;
        v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, tight, strlen(tight)) && !sb_view_layout(v, 30));
        x = by_id(v, "x");
        y = by_id(v, "y");
        fa = fill(v, x, 0x123456);
        fb = fill(v, y, 0x654321);
        assert(fa->w == 5 && fb->w == 5 && fa->x == 0 && fb->x == 45);
        assert(strstr(sb_view_text(v), "X") && strstr(sb_view_text(v), "Y"));
        sb_view_destroy(v);
    }
    {
        /* flex: <grow> 0 auto retains each definite width as its basis.
         * The whitespace-only item has an automatic basis of zero. */
        const char *auto_basis =
            "<div style='display:flex;gap:5px'>"
            "<div id=x style='flex:1 0 auto;width:20px;padding:2px;border:1px solid #111111;"
            "background-color:#123456'>X</div>"
            "<div id=y style='flex:2 0 auto;width:40px;box-sizing:border-box;padding:2px;"
            "border:1px solid #222222;background-color:#654321'>Y</div>"
            "<div id=z style='flex:1 0 auto;background-color:#abcdef'>  \n </div></div>";
        size_t x, y, z;
        const sb_command *fz;
        v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, auto_basis, strlen(auto_basis)) &&
               !sb_view_layout(v, 180));
        x = by_id(v, "x");
        y = by_id(v, "y");
        z = by_id(v, "z");
        fa = fill(v, x, 0x123456);
        fb = fill(v, y, 0x654321);
        fz = fill(v, z, 0xabcdef);
        /* Outer bases 26 and 40, plus gaps 10, leave 104px to grow 1:2:1. */
        assert(fa->x == 0 && fa->w == 52);
        assert(fb->x == 57 && fb->w == 92);
        assert(fz->x == 154 && fz->w == 26);
        /* No flex shrinking: the 26px and 40px bases remain intact. */
        assert(!sb_view_layout(v, 50));
        fa = fill(v, x, 0x123456);
        fb = fill(v, y, 0x654321);
        fz = fill(v, z, 0xabcdef);
        assert(fa->x == 0 && fa->w == 26);
        assert(fb->x == 31 && fb->w == 40);
        assert(fz->x == 76 && fz->w == 0);
        sb_view_destroy(v);
    }
    puts("flex layout checks passed");
    return 0;
}
