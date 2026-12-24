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
static void cross_alignment_checks(void) {
    const char *html = "<div style='display:grid;width:100px;grid-template-columns:1fr 1fr;"
                       "grid-template-rows:60px 80px;row-gap:5px;align-items:center'>"
                       "<div id=a style='height:20px;margin-top:3px;margin-bottom:7px;"
                       "background:#aa0000;overflow:hidden'><a id=link href='#x'>X</a></div>"
                       "<div id=b style='height:20px;margin-top:3px;margin-bottom:7px;"
                       "align-self:end;background:#00aa00'></div>"
                       "<div id=c style='height:20px;margin-top:3px;margin-bottom:7px;"
                       "align-self:start;background:#0000aa'></div>"
                       "<div id=d style='height:20px;margin-top:3px;margin-bottom:7px;"
                       "position:relative;top:2px;background:#aaaa00'>"
                       "<a id=inner href='#y'>Y</a></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->y == 18);
    assert(fill(v, by_id(v, "b"), 0x00aa00)->y == 33);
    assert(fill(v, by_id(v, "c"), 0x0000aa)->y == 68);
    assert(fill(v, by_id(v, "d"), 0xaaaa00)->y == 95);
    const sb_command *link = link_text(v, by_id(v, "link"));
    assert(link->y == 18 && sb_view_link_at(v, link->x, link->y) == by_id(v, "link"));
    link = link_text(v, by_id(v, "inner"));
    assert(link->y == 95 && sb_view_link_at(v, link->x, link->y) == by_id(v, "inner"));
    sb_view_destroy(v);
    html = "<div style='display:grid;width:80px;grid-template-columns:20px 20px 20px 20px;"
           "grid-template-rows:80px;align-items:end'>"
           "<div id=a style='height:20px;margin-top:auto;background:#aa0000'></div>"
           "<div id=b style='height:20px;margin-bottom:auto;background:#00aa00'></div>"
           "<div id=c style='height:20px;margin-top:auto;margin-bottom:auto;align-self:start;"
           "background:#0000aa'></div><div id=d style='align-self:stretch;background:#aaaa00'></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->y == 60);
    assert(fill(v, by_id(v, "b"), 0x00aa00)->y == 0);
    assert(fill(v, by_id(v, "c"), 0x0000aa)->y == 30);
    assert(fill(v, by_id(v, "d"), 0xaaaa00)->h == 80);
    sb_view_destroy(v);
}
/* A grid track can supply a definite height to a child without an
 * explicit height. Its own lines must use that height for alignment. */
static void nested_lines(void) {
    const char *html =
        "<style>main{display:grid;grid-template-rows:100px 100px;row-gap:5px}"
        "section{display:flex;flex-flow:wrap-reverse row;place-content:flex-start end}"
        "article{display:grid;grid-template-rows:20px;place-content:center;grid-template-columns:40px}"
        "a{width:40px;height:20px;background:blue}</style>"
        "<main><section><a id=a href=a>A</a><a id=b href=b>B</a></section>"
        "<article><a id=c href=c>C</a></article></main>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 60));
    const sb_command *a = fill(v, by_id(v, "a"), 0xff), *b = fill(v, by_id(v, "b"), 0xff);
    const sb_command *c = fill(v, by_id(v, "c"), 0xff);
    assert(a->x == 20 && a->y == 80 && b->x == 20 && b->y == 60);
    assert(c->x == 10 && c->y == 145 && sb_view_height(v) == 205);
    assert(sb_view_link_at(v, a->x, a->y) == by_id(v, "a"));
    assert(sb_view_link_at(v, c->x, c->y) == by_id(v, "c"));
    assert(!sb_view_layout(v, 90));
    a = fill(v, by_id(v, "a"), 0xff); b = fill(v, by_id(v, "b"), 0xff);
    assert(a->x == 10 && b->x == 50 && a->y == 80 && b->y == 80);
    sb_view_destroy(v);
}
static void auto_width_checks(void) {
    const char *html = "<style>main{display:grid;place-items:center;grid-template-columns:80px;"
                       "grid-template-rows:repeat(4,60px)}p{background:blue;padding:2px}"
                       "#b{margin-left:auto}#c{justify-self:end}#d{justify-self:start}</style>"
                       "<main><p id=a>  ab   cd  </p><p id=b>x</p>"
                       "<p id=c>abcdefghij abcdefghij</p><p id=d></p></main>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 80));
    const sb_command *a = fill(v, by_id(v, "a"), 0xff), *b = fill(v, by_id(v, "b"), 0xff);
    const sb_command *c = fill(v, by_id(v, "c"), 0xff), *d = fill(v, by_id(v, "d"), 0xff);
    /* The 29px item centers at 25.5px in an 80px track. */
    assert(a->x == 26 && a->w == 29 && a->y == 18 && a->h == 24);
    assert(b->x == 71 && b->w == 9);
    assert(c->x == 0 && c->w == 80 && c->h == 44);
    assert(d->x == 0 && d->w == 4);
    sb_view_destroy(v);
}

static void place_checks(void) {
    const char *html = "<style>main{display:grid;grid-template-columns:80px 80px;"
                       "grid-template-rows:60px 60px;gap:10px;place-items:center}"
                       "a{width:20px;height:20px;background:blue}"
                       "#a{width:24px;margin:3px 6px 5px 2px}"
                       "#b{place-self:start right;position:relative;left:-2px}"
                       "#c{place-self:end right;margin-right:auto}"
                       "#d{place-self:end;width:50%;padding:2px;box-sizing:border-box}</style>"
                       "<main><a id=a href='#one'>A</a><a id=b href='#two'>B</a>"
                       "<a id=c>C</a><a id=d>D</a></main>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 170));
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, 170 * zoom));
        size_t a = by_id(v, "a"), b = by_id(v, "b");
        const sb_command *first = fill(v, a, 0xff), *second = fill(v, b, 0xff);
        const sb_command *third = fill(v, by_id(v, "c"), 0xff);
        const sb_command *fourth = fill(v, by_id(v, "d"), 0xff);
        assert(first->x == 26 * zoom && first->y == 19 * zoom);
        assert(second->x == 148 * zoom && second->y == 0);
        assert(third->x == 0 && third->y == 110 * zoom);
        assert(fourth->x == 130 * zoom && fourth->w == 40 * zoom && fourth->y == 110 * zoom);
        assert(sb_view_link_at(v, first->x, first->y) == a);
        assert(sb_view_link_at(v, second->x, 0) == b && !sb_view_link_at(v, second->x - 1, 0));
    }
    sb_view_destroy(v);
}

/* The third row starts at 2 * (27px + 5.4px), even though the rows
 * extend below the container. Truncating each gap would put it at 64. */
static void overflowing_percentage_rows(void) {
    const char *html = "<div style='display:grid;height:54px;grid-template-rows:repeat(3,50%);"
        "row-gap:10%;align-content:start'><div></div><div></div>"
        "<div id=last style='background:#aa0000'></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 150));
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, 100 * zoom));
        const sb_command *last = fill(v, by_id(v, "last"), 0xaa0000);
        assert(last->y == 65 * zoom && last->h == 27 * zoom);
    }
    sb_view_destroy(v);
}
static void justify_checks(void) {
    const char *values[] = {"start", "end", "center", "space-between", "space-around", "space-evenly"};
    const int positions[][3] = {{0,15,30}, {60,75,90}, {30,45,60},
                                {0,45,90}, {10,45,80}, {15,45,75}};
    for (size_t k = 0; k < sizeof(values) / sizeof(values[0]); ++k) {
        char html[768];
        snprintf(html, sizeof html, "<div style='display:grid;width:100px;grid-template-columns:10px 10px 10px;"
                 "gap:5px;justify-content:%s'><div id=a style='background:#aa0000'><a id=link href='#x'>A</a></div>"
                 "<div hidden></div><div id=b style='background:#00aa00'>B</div>"
                 "<div id=c style='background:#0000aa'>C</div></div>", values[k]);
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
        snprintf(html, sizeof html, "<div style='display:grid;width:100px;grid-template-columns:10px;"
                 "justify-content:%s'><div id=a style='background:#aa0000'>A</div></div>", single[k]);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 150));
        assert(fill(v, by_id(v, "a"), 0xaa0000)->x == (k ? 45 : 0));
        sb_view_destroy(v);
    }
    const char *growth = "<div style='display:grid;width:100px;grid-template-columns:10px 1fr;"
                         "justify-content:end'><div id=a style='background:#aa0000'>A</div>"
                         "<div id=b style='background:#00aa00'>B</div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, growth, strlen(growth)) && !sb_view_layout(v, 150));
    assert(fill(v, by_id(v, "a"), 0xaa0000)->x == 0 && fill(v, by_id(v, "b"), 0x00aa00)->x == 10);
    sb_view_destroy(v);
    const char *overflow = "<div style='display:grid;width:20px;grid-template-columns:15px 15px;"
                           "gap:5px;justify-content:end'><div id=a style='background:#aa0000'>A</div>"
                           "<div id=b style='background:#00aa00'>B</div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, overflow, strlen(overflow)) && !sb_view_layout(v, 100));
    /* End alignment keeps the final edge at 20px even when 35px of
     * tracks and gap overflow the grid's starting edge. */
    assert(fill(v, by_id(v, "a"), 0xaa0000)->x == -15 && fill(v, by_id(v, "b"), 0x00aa00)->x == 5);
    sb_view_destroy(v);
}
static void align_content_checks(void) {
    static const struct { const char *value; int first, second; } fixed[] = {
        {"start", 0, 30}, {"end", 60, 90}, {"center", 30, 60},
        {"space-between", 0, 90}, {"space-around", 15, 75},
        {"space-evenly", 20, 70}, {"stretch", 0, 30}
    };
    for (size_t i = 0; i < sizeof fixed / sizeof fixed[0]; ++i) {
        char html[512];
        snprintf(html, sizeof html,
                 "<div style='display:grid;width:50px;height:120px;grid-template-columns:50px;"
                 "grid-template-rows:20px 30px;row-gap:10px;align-content:%s'>"
                 "<div id=a style='background:#aa0000'></div>"
                 "<div id=b style='background:#00aa00'></div></div>", fixed[i].value);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(v, zoom * 100));
            const sb_command *a = fill(v, by_id(v, "a"), 0xaa0000);
            const sb_command *b = fill(v, by_id(v, "b"), 0x00aa00);
            assert(a->y == fixed[i].first * zoom && b->y == fixed[i].second * zoom &&
                   a->h == 20 * zoom && b->h == 30 * zoom);
        }
        sb_view_destroy(v);
    }
    static const struct { const char *value; int first, second, height; } automatic[] = {
        {"stretch", 0, 60, 50}, {"space-between", 0, 90, 20}, {"center", 30, 60, 20}
    };
    for (size_t i = 0; i < sizeof automatic / sizeof automatic[0]; ++i) {
        char html[512];
        snprintf(html, sizeof html,
                 "<div style='display:grid;width:50px;height:110px;grid-template-columns:50px;"
                 "row-gap:10px;align-content:%s'><div id=a style='background:#aa0000'>A</div>"
                 "<div id=b style='background:#00aa00'>B</div></div>", automatic[i].value);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
        const sb_command *a = fill(v, by_id(v, "a"), 0xaa0000);
        const sb_command *b = fill(v, by_id(v, "b"), 0x00aa00);
        assert(a->y == automatic[i].first && b->y == automatic[i].second &&
               a->h == automatic[i].height && b->h == automatic[i].height);
        sb_view_destroy(v);
    }
}
static void asymmetric_padding_check(void) {
    const char *html = "<div style='display:grid;grid-template-columns:1fr;"
        "grid-template-rows:40px;padding:2px 5px 7px 11px;border:1px solid #000000'>"
        "<div id=item style='padding:3px 4px 8px 6px;border:1px solid #000000;"
        "background-color:#abcdef'>x</div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    const sb_command *c;
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    c = fill(v, by_id(v, "item"), 0xabcdef);
    assert(c->x == 12 && c->y == 3 && c->w == 82 && c->h == 40);
    sb_view_destroy(v);
    html = "<div style='display:grid;grid-template-columns:1fr;width:100px'><div id=item "
           "style='padding:10% 0;background-color:#abcdef'>x</div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    c = fill(v, by_id(v, "item"), 0xabcdef);
    assert(c->h == 40);
    sb_view_destroy(v);
}
int main(void) {
    cross_alignment_checks();
    nested_lines();
    auto_width_checks();
    place_checks();
    justify_checks();
    overflowing_percentage_rows();
    align_content_checks();
    asymmetric_padding_check();
    const char *html = "<style>#grid{display:grid;grid-template-columns:1fr 2fr;gap:5px 10px;"
                       "padding:10px;border:2px solid #010101}"
                       ".item{margin:1px;padding:2px;border:1px solid #111111}"
                       "#a{background-color:#a00000}#b{background-color:#00b000}"
                       "#c{background-color:#0000c0}#d{background-color:#d0d000}"
                       "#e{background-color:#e000e0}#hidden{display:none}"
                       "@media (max-width:200px){#grid{display:block}}</style>"
                       "<div id=grid> \n <div id=a class=item><a id=first href='#a'>Alpha</a></div>"
                       "<div id=hidden>hidden</div>"
                       " <div id=b class=item><a id=second href='#b'>Beta</a><br>b2<br>b3</div>"
                       "<div id=c class=item><span>Charlie</span><br>c2</div>"
                       "<div id=d class=item>Delta</div><div id=e class=item>Echo</div></div>"
                       "<p id=after>After</p>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    size_t grid, a, b, c, d, e, first, second, after, old_used;
    const sb_command *fa, *fb, *fc, *fd, *fe, *ca, *cb;
    const char *text, *ta, *tb, *tc, *td, *te;
    sb_command *old_commands;
    sb_limits limits;
    int old_height;
    unsigned parses, reflows;
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 301));
    grid = by_id(v, "grid");
    a = by_id(v, "a");
    b = by_id(v, "b");
    c = by_id(v, "c");
    d = by_id(v, "d");
    e = by_id(v, "e");
    first = by_id(v, "first");
    second = by_id(v, "second");
    after = by_id(v, "after");
    assert(v->doc.nodes[grid].style.grid && v->doc.nodes[grid].style.grid_count == 2);
    assert(v->doc.nodes[grid].style.grid_columns[0] == SB_FLEX_ONE &&
           v->doc.nodes[grid].style.grid_columns[1] == 2 * SB_FLEX_ONE);
    assert(v->doc.nodes[grid].style.row_gap == 5 && v->doc.nodes[grid].style.gap == 10);
    fa = fill(v, a, 0xa00000);
    fb = fill(v, b, 0x00b000);
    fc = fill(v, c, 0x0000c0);
    fd = fill(v, d, 0xd0d000);
    fe = fill(v, e, 0xe000e0);
    /* Parent content 277, minus 10 gap = 267; tracks are 89 and 178.
     * Each background excludes its 1px margins but includes border/padding. */
    assert(fa->x == 13 && fa->w == 87 && fb->x == 112 && fb->w == 176);
    assert(fc->x == fa->x && fc->w == fa->w && fd->x == fb->x && fd->w == fb->w);
    assert(fe->x == fa->x && fe->w == fa->w);
    assert(fa->y == fb->y && fa->h == fb->h && fb->h >= 3 * 20 + 6);
    assert(fc->y == fa->y + fa->h + 7 && fc->y == fd->y && fc->h == fd->h);
    assert(fe->y == fc->y + fc->h + 7);
    assert(v->layout.target_y[after] >= fe->y + fe->h + 1);
    ca = link_text(v, first);
    cb = link_text(v, second);
    assert(sb_view_link_at(v, ca->x, ca->y) == first);
    assert(sb_view_link_at(v, cb->x, cb->y) == second);
    assert(sb_view_focus_next(v, 0) == first && sb_view_focus_next(v, 0) == second);
    text = sb_view_text(v);
    ta = strstr(text, "Alpha");
    tb = strstr(text, "Beta");
    tc = strstr(text, "Charlie");
    td = strstr(text, "Delta");
    te = strstr(text, "Echo");
    assert(ta && tb && tc && td && te && ta < tb && tb < tc && tc < td && td < te);
    assert(!strstr(text, "hidden") && sb_view_find(v, "Charlie", 0));
    parses = v->parses;
    assert(!sb_view_layout(v, 450) && !sb_view_set_zoom(v, 150));
    fa = fill(v, a, 0xa00000);
    fb = fill(v, b, 0x00b000);
    fc = fill(v, c, 0x0000c0);
    /* Content 414, scaled column gap 15 -> tracks 133 and 266. */
    assert(fa->x == 20 && fa->w == 129 && fb->x == 168 && fb->w == 262);
    assert(fc->y == fa->y + fa->h + 12); /* margins 2+2 plus scaled row gap 8 */
    assert(!sb_view_layout(v, 301) && v->doc.nodes[grid].style.grid);
    assert(!sb_view_layout(v, 300) && !v->doc.nodes[grid].style.grid);
    fa = fill(v, a, 0xa00000);
    fb = fill(v, b, 0x00b000);
    fc = fill(v, c, 0x0000c0);
    assert(fb->y >= fa->y + fa->h && fc->y >= fb->y + fb->h);
    assert(!sb_view_set_zoom(v, 100) && v->doc.nodes[grid].style.grid);
    assert(v->parses == parses);
    old_commands = v->layout.commands;
    old_used = v->used;
    old_height = v->layout.height;
    reflows = v->reflows;
    limits = v->limits;
    v->limits.commands = 0;
    assert(sb_view_layout(v, 250) == -1);
    assert(v->layout.commands == old_commands && v->layout.width == 300 &&
           v->layout.height == old_height && v->used == old_used && v->reflows == reflows);
    assert(v->doc.nodes[grid].style.grid && v->parses == parses);
    v->limits = limits;
    assert(!sb_view_layout(v, 250));
    sb_view_destroy(v);
    {
        const char *fallback = "<div style='display:grid;grid-template-columns:1fr 2fr'>nonwhite"
                               "<div id=x style='background-color:#123456'>X</div>"
                               "<div id=y style='background-color:#654321'>Y</div></div>";
        v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, fallback, strlen(fallback)) && !sb_view_layout(v, 100));
        fa = fill(v, by_id(v, "x"), 0x123456);
        fb = fill(v, by_id(v, "y"), 0x654321);
        assert(fa->y >= 20 && fb->y >= fa->y + fa->h);
        text = sb_view_text(v);
        ta = strstr(text, "nonwhite");
        tb = strstr(text, "X");
        tc = strstr(text, "Y");
        assert(ta && tb && tc && ta < tb && tb < tc);
        sb_view_destroy(v);
    }
    {
        const char *mixed = "<div id=grid style='display:grid;grid-template-columns:30px 1fr;"
                            "grid-template-rows:25px;gap:3px 5px'>"
                            "<div id=a style='background-color:#a00000'></div>"
                            "<div id=b style='background-color:#00b000'>B</div>"
                            "<div id=c style='background-color:#0000c0'>C<br>C2</div>"
                            "<div id=d style='background-color:#d0d000'></div></div>";
        v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, mixed, strlen(mixed)) && !sb_view_layout(v, 100));
        grid = by_id(v, "grid");
        a = by_id(v, "a");
        b = by_id(v, "b");
        c = by_id(v, "c");
        d = by_id(v, "d");
        assert(v->doc.nodes[grid].style.grid_columns[0] == -30 &&
               v->doc.nodes[grid].style.grid_columns[1] == SB_FLEX_ONE);
        assert(v->doc.nodes[grid].style.grid_row_count == 1 &&
               v->doc.nodes[grid].style.grid_rows[0] == -25);
        fa = fill(v, a, 0xa00000);
        fb = fill(v, b, 0x00b000);
        fc = fill(v, c, 0x0000c0);
        fd = fill(v, d, 0xd0d000);
        assert(fa->x == 0 && fa->w == 30 && fb->x == 35 && fb->w == 65);
        assert(fa->y == 0 && fb->y == 0 && fa->h == 25 && fb->h == 25);
        assert(fc->x == 0 && fd->x == 35 && fc->y == 28 && fd->y == 28);
        assert(fc->h == 40 && fd->h == 40);
        sb_view_destroy(v);
    }
    {
        const char *fixed_clip =
            "<div style='display:grid;grid-template-rows:20px 40px;row-gap:8px'>"
            "<section id=clip style='overflow:clip;margin:1px;border:1px solid #111111;"
            "background-color:#a00000'><a id=linked "
            "href='#target'>One<br>Two<br>Three</a></section>"
            "<div id=secondrow style='background-color:#00b000'>Later</div></div>";
        size_t clip, linked, secondrow;
        const sb_command *one = NULL, *three = NULL;
        int found_clip = 0, borders = 0;
        v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, fixed_clip, strlen(fixed_clip)) &&
               !sb_view_layout(v, 100));
        clip = by_id(v, "clip");
        linked = by_id(v, "linked");
        secondrow = by_id(v, "secondrow");
        fa = fill(v, clip, 0xa00000);
        fb = fill(v, secondrow, 0x00b000);
        assert(fa->y == 1 && fa->h == 18 && fb->y == 28 && fb->h == 40);
        for (size_t i = 0; i < v->layout.count; i++) {
            const sb_command *cmd = &v->layout.commands[i];
            if (cmd->op == SB_TEXT && cmd->text && !strcmp(cmd->text, "One"))
                one = cmd;
            if (cmd->op == SB_TEXT && cmd->text && !strcmp(cmd->text, "Three"))
                three = cmd;
            if (cmd->op == SB_FILL) {
                assert((int64_t)cmd->y + cmd->h <= 20 || cmd->y >= 28);
                if (cmd->node == clip && cmd->color == 0x111111) {
                    assert(cmd->y >= 1 && (int64_t)cmd->y + cmd->h <= 19);
                    borders++;
                }
            }
            if (cmd->op == SB_PUSH_CLIP && cmd->node == clip) {
                assert(cmd->y >= 1 && (int64_t)cmd->y + cmd->h <= 19);
                found_clip = 1;
            }
        }
        assert(found_clip && borders == 4 && one && three);
        assert(!one->fully_clipped && three->fully_clipped);
        assert(sb_view_find(v, "One", 0) && !sb_view_find(v, "Three", 0));
        assert(sb_view_link_at(v, one->x, one->y) == linked);
        assert(sb_view_link_at(v, three->x, three->y) != linked);
        assert(strstr(sb_view_text(v), "Three"));
        sb_view_destroy(v);
    }
    puts("grid layout checks passed");
    return 0;
}
