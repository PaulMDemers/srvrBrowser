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
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing id"); return 0;
}
static const sb_command *fill(const sb_view *v, const char *id) {
    size_t node = by_id(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_FILL && v->layout.commands[i].node == node &&
            v->layout.commands[i].color == 0xaa0000) return &v->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void block_sizes(void) {
    const char *box[] = {"content-box", "border-box"};
    for (int k = 0; k < 2; ++k) {
        char html[512];
        int n = snprintf(html, sizeof html, "<div id=a style='box-sizing:%s;width:10px;height:10px;"
            "min-width:40px;max-width:20px;min-height:40px;max-height:20px;"
            "padding:3px;border:2px solid blue;background:#aa0000'></div>"
            "<div id=b style='width:10px;height:10px;background:#aa0000'></div>", box[k]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html, 100);
        const sb_command *a = fill(v, "a"), *b = fill(v, "b");
        assert(a->x == 0 && a->y == 0 && a->w == (k ? 40 : 50) && a->h == (k ? 40 : 50));
        assert(b->y == a->h);
        assert(!sb_view_layout(v, 200) && !sb_view_set_zoom(v, 200));
        a = fill(v, "a"); b = fill(v, "b");
        assert(a->w == (k ? 80 : 100) && a->h == (k ? 80 : 100) && b->y == a->h);
        sb_view_destroy(v);
    }
    sb_view *v = page("<div style='width:80px'><div id=a style='width:10px;min-width:50%;"
                      "height:10px;background:#aa0000'></div></div>", 100);
    assert(fill(v, "a")->w == 40);
    sb_view_destroy(v);
}
static void beside_float(void) {
    const char *html = "<div style='width:100px;height:60px'>"
        "<div style='float:left;width:40px;height:20px;background:blue'></div>"
        "<div id=a style='display:flow-root;width:10px;min-width:50px;height:10px;background:#aa0000'></div>"
        "</div>";
    sb_view *v = page(html, 100);
    assert(fill(v, "a")->x == 40 && fill(v, "a")->y == 0 && fill(v, "a")->w == 50);
    sb_view_destroy(v);
    html = "<div style='width:100px;height:60px'>"
           "<div style='float:left;width:40px;height:20px;background:blue'></div>"
           "<div id=a style='display:flow-root;width:10px;min-width:70px;height:10px;background:#aa0000'></div>"
           "</div>";
    v = page(html, 100);
    assert(fill(v, "a")->x == 0 && fill(v, "a")->y == 20 && fill(v, "a")->w == 70);
    sb_view_destroy(v);
}
static void container_distribution(void) {
    const char *modes[] = {"flex", "grid"};
    for (size_t k = 0; k < 2; ++k) {
        char html[512];
        int n = snprintf(html, sizeof html, "<div style='display:%s;width:80px;min-height:80px;"
            "align-items:end;%s'><div id=a style='width:20px;height:20px;background:#aa0000'>"
            "<a id=link href='#x'>X</a></div></div>", modes[k],
            k ? "grid-template-columns:1fr" : "");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html, 100);
        const sb_command *a = fill(v, "a");
        assert(a->y == 60 && a->h == 20 && sb_view_height(v) == 80);
        assert(sb_view_link_at(v, 1, 61) == by_id(v, "link"));
        sb_view_destroy(v);
    }
}
static void flex_item_minimums(void) {
    const char *first[] = {"flex:1;min-%s:60px", "flex:1;min-%s:10px",
                           "flex:1 0 auto;%s:10px;min-%s:60px", "flex:2;min-%s:65px"};
    const char *other[] = {"flex:1", "flex:1", "flex:1 0 auto;%s:20px", "flex:1"};
    const int expected[][3] = {{60,20,20}, {33,34,33}, {60,20,20}, {65,18,17}};
    for (int column = 0; column < 2; ++column) for (int k = 0; k < 4; ++k) {
        const char *axis = column ? "height" : "width";
        char a[128], b[128], html[1024];
        if (k == 2) {
            snprintf(a, sizeof a, first[k], axis, axis);
            snprintf(b, sizeof b, other[k], axis);
        } else {
            snprintf(a, sizeof a, first[k], axis);
            snprintf(b, sizeof b, "%s", other[k]);
        }
        int n = snprintf(html, sizeof html, "<div style='display:flex;flex-direction:%s;"
            "width:100px;height:100px;align-items:start'>"
            "<div id=a style='%s;%s:10px;background:#aa0000'></div>"
            "<div id=b style='%s;%s:10px;background:#aa0000'></div>"
            "<div id=c style='%s;%s:10px;background:#aa0000'></div></div>",
            column ? "column" : "row", a, column ? "width" : "height",
            b, column ? "width" : "height", b, column ? "width" : "height");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html, 100);
        const sb_command *x = fill(v, "a"), *y = fill(v, "b"), *z = fill(v, "c");
        if (column) {
            assert(x->h == expected[k][0] && y->h == expected[k][1] && z->h == expected[k][2]);
            assert(x->y == 0 && y->y == x->h && z->y == x->h + y->h);
        } else {
            assert(x->w == expected[k][0] && y->w == expected[k][1] && z->w == expected[k][2]);
            assert(x->x == 0 && y->x == x->w && z->x == x->w + y->w);
        }
        sb_view_destroy(v);
    }
    for (int column = 0; column < 2; ++column) {
        const char *axis = column ? "height" : "width";
        char html[1024];
        int n = snprintf(html, sizeof html, "<div style='display:flex;flex-direction:%s;"
            "width:100px;height:100px;align-items:stretch'>"
            "<div id=a style='flex:1;min-%s:80px;background:#aa0000'></div>"
            "<div id=b style='flex:1;min-%s:50px;background:#aa0000'></div></div>",
            column ? "column" : "row", axis, axis);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html, 100);
        const sb_command *a = fill(v, "a"), *b = fill(v, "b");
        if (column) assert(a->h == 80 && b->h == 50 && b->y == 80);
        else assert(a->w == 80 && b->w == 50 && b->x == 80);
        sb_view_destroy(v);
        n = snprintf(html, sizeof html, "<div style='display:flex;flex-direction:%s;flex-wrap:wrap;"
            "width:100px;height:100px;gap:5px;align-content:start'>"
            "<div id=a style='flex:1;min-%s:60px;%s:10px;background:#aa0000'></div>"
            "<div id=b style='flex:1;min-%s:60px;%s:10px;background:#aa0000'></div></div>",
            column ? "column" : "row", axis, column ? "width" : "height",
            axis, column ? "width" : "height");
        assert(n > 0 && (size_t)n < sizeof html);
        v = page(html, 100);
        a = fill(v, "a"); b = fill(v, "b");
        if (column) assert(a->h == 100 && b->h == 100 && a->x == 0 && b->x == 15);
        else assert(a->w == 100 && b->w == 100 && a->y == 0 && b->y == 15);
        sb_view_destroy(v);
    }
}
static void intrinsic_plain_text(void) {
    const int available[] = {100, 30, 10};
    const int expected[] = {45, 30, 20};
    for (size_t i = 0; i < sizeof available / sizeof available[0]; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html, "<div style='width:%dpx'><div id=a "
                         "style='width:fit-content;background:#aa0000'>aaaa bbbb</div></div>", available[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html, 100);
        assert(fill(v, "a")->w == expected[i]);
        sb_view_destroy(v);
    }
    const char *html = "<div style='position:relative;width:100px;height:40px'>"
                       "<div id=a style='position:absolute;left:10px;background:#aa0000'>aaaa bbbb</div>"
                       "</div>";
    sb_view *v = page(html, 100);
    assert(fill(v, "a")->x == 10 && fill(v, "a")->w == 45);
    sb_view_destroy(v);
    html = "<div style='position:relative;width:100px;height:40px'>"
           "<div id=a style='position:absolute;left:10px;right:20px;background:#aa0000'>aaaa bbbb</div>"
           "</div>";
    v = page(html, 100);
    assert(fill(v, "a")->x == 10 && fill(v, "a")->w == 70);
    sb_view_destroy(v);
    const char *containers[] = {"display:grid;grid-template-columns:1fr",
                                "display:flex;flex-direction:row",
                                "display:flex;flex-direction:column"};
    for (size_t i = 0; i < sizeof containers / sizeof containers[0]; ++i) {
        char input[512];
        int n = snprintf(input, sizeof input, "<div style='%s;width:100px'><div id=a "
                         "style='width:fit-content;background:#aa0000'>aaaa bbbb</div></div>", containers[i]);
        assert(n > 0 && (size_t)n < sizeof input);
        v = page(input, 100);
        assert(fill(v, "a")->w == 45);
        sb_view_destroy(v);
    }
}
int main(void) {
    block_sizes(); beside_float(); container_distribution(); flex_item_minimums(); intrinsic_plain_text();
    puts("minimum size geometry passed");
    return 0;
}
