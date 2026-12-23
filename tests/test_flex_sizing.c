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
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    return v;
}
static const sb_command *fill(const sb_view *v, const char *id) {
    for (size_t n = 0; n < v->doc.count; ++n) if (!strcmp(v->doc.nodes[n].id, id))
        for (size_t i = 0; i < v->layout.count; ++i)
            if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL &&
                v->layout.commands[i].color == 0xaa0000) return &v->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void pair(const char *container, const char *a, const char *b,
                 int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<div style='display:flex;%s'><div id=a style='%s;background:#aa0000'></div>"
        "<div id=b style='%s;background:#aa0000'></div></div>", container, a, b);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = page(html);
    const sb_command *first = fill(v, "a"), *second = fill(v, "b");
    assert(first->x == ax && first->y == ay && first->w == aw && first->h == ah);
    assert(second->x == bx && second->y == by && second->w == bw && second->h == bh);
    sb_view_destroy(v);
}
static void repeated_freezes(void) {
    /* Initial proportional target sizes are 44.44/33.33/22.22. Freezing A at 60 makes
     * B's next tentative size 24, so it must subsequently freeze at 30. */
    const char *html = "<div style='display:flex;width:100px;height:20px'>"
        "<div id=a style='flex:0 1 80px;min-width:60px;background:#aa0000'></div>"
        "<div id=b style='flex:0 1 60px;min-width:30px;background:#aa0000'></div>"
        "<div id=c style='flex:0 1 40px;min-width:0;background:#aa0000'></div></div>";
    sb_view *v = page(html);
    const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c");
    assert(a->x == 0 && a->w == 60 && b->x == 60 && b->w == 30 && c->x == 90 && c->w == 10);
    sb_view_destroy(v);
    /* A zero shrink factor fixes its basis; the other absorbs the deficit. */
    pair("width:100px;height:20px", "flex:0 0 70px", "flex:0 1 50px",
         0,0,70,20, 70,0,30,20);
    /* Two non-shrinking items overflow rather than silently losing width. */
    pair("width:100px;height:20px", "flex:0 0 80px", "flex:0 0 50px",
         0,0,80,20, 80,0,50,20);
    /* Infeasible positive minimums remain in overflow after both freeze. */
    pair("width:100px;height:20px", "flex:0 1 80px;min-width:80px",
         "flex:0 1 50px;min-width:50px", 0,0,80,20, 80,0,50,20);
}
static void indefinite_column_basis(void) {
    const char *html = "<div style='display:flex;flex-direction:column;width:40px'>"
        "<div id=a style='flex:1 1 0%;min-height:0;background:#aa0000'>A</div>"
        "<div id=b style='flex:1 1 0px;min-height:0;background:#aa0000'>B</div></div>";
    sb_view *v = page(html);
    const sb_command *a = fill(v, "a"), *b = fill(v, "b");
    assert(a->y == 0 && a->h == 16 && b->y == 16 && b->h == 0);
    sb_view_destroy(v);
}
static void automatic_content_minimums(void) {
    /* The longest unbreakable ASCII word is 50px with this test font. */
    const char *row_styles[] = {"", "min-width:0", "width:30px"};
    const int row_first[] = {50, 20, 30}, row_second[] = {0, 20, 10};
    for (size_t i = 0; i < 3; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html, "<div style='display:flex;width:40px;height:20px'>"
            "<div id=a style='flex:1;%s;background:#aa0000'>abcdefghij</div>"
            "<div id=b style='flex:1;background:#aa0000'></div></div>", row_styles[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html);
        assert(fill(v, "a")->w == row_first[i] && fill(v, "b")->w == row_second[i]);
        assert(fill(v, "b")->x == row_first[i]);
        sb_view_destroy(v);
    }
    const char *multi = "<div style='display:flex;width:40px;height:20px'>"
        "<div id=a style='flex:1;background:#aa0000'>aa bbbbbb</div>"
        "<div id=b style='flex:1;background:#aa0000'></div></div>";
    sb_view *v = page(multi);
    assert(fill(v, "a")->w == 30 && fill(v, "b")->w == 10);
    sb_view_destroy(v);

    /* Two 16px lines give the column item's natural height as 32px. */
    const char *column_styles[] = {"", "min-height:0", "height:20px"};
    const int container_height[] = {20, 20, 30};
    const int column_first[] = {32, 10, 20}, column_second[] = {0, 10, 10};
    for (size_t i = 0; i < 3; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html, "<div style='display:flex;flex-direction:column;"
            "width:40px;height:%dpx;line-height:16px'>"
            "<div id=a style='flex:1;%s;background:#aa0000'>A<br>B</div>"
            "<div id=b style='flex:1;background:#aa0000'></div></div>",
            container_height[i], column_styles[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        v = page(html);
        assert(fill(v, "a")->h == column_first[i] && fill(v, "b")->h == column_second[i]);
        assert(fill(v, "b")->y == column_first[i]);
        sb_view_destroy(v);
    }
}
static void maximum_clamps(void) {
    const int extents[] = {180, 150, 75};
    const int first[] = {100, 100, 50}, second[] = {80, 50, 25};
    for (int column = 0; column < 2; ++column) for (size_t i = 0; i < 3; ++i) {
        char container[128], a[128];
        int n = snprintf(container, sizeof container, column ? "width:20px;height:%dpx;flex-direction:column"
                                                            : "width:%dpx;height:20px", extents[i]);
        assert(n > 0 && (size_t)n < sizeof container);
        n = snprintf(a, sizeof a, "flex:0 1 200px;max-%s:100px", column ? "height" : "width");
        assert(n > 0 && (size_t)n < sizeof a);
        if (column) pair(container, a, "flex:0 1 100px", 0,0,20,first[i], 0,first[i],20,second[i]);
        else pair(container, a, "flex:0 1 100px", 0,0,first[i],20, first[i],0,second[i],20);
    }
    pair("width:100px;height:20px", "flex:1 1 20px;max-width:30px", "flex:1 1 20px",
         0,0,30,20, 30,0,70,20);
    pair("width:20px;height:100px;flex-direction:column", "flex:1 1 20px;max-height:30px",
         "flex:1 1 20px", 0,0,20,30, 0,30,20,70);
    /* Both maxed items leave 30px, consumed by the second auto margin. */
    pair("width:100px;height:20px", "flex:1 1 20px;max-width:30px",
         "flex:1 1 20px;max-width:40px;margin-left:auto", 0,0,30,20, 60,0,40,20);
    pair("width:20px;height:100px;flex-direction:column", "flex:1 1 20px;max-height:30px",
         "flex:1 1 20px;max-height:40px;margin-top:auto", 0,0,20,30, 0,60,20,40);
    /* A conflicting minimum overrides the first item's maximum. */
    pair("width:100px;height:20px", "flex:1 1 20px;min-width:40px;max-width:30px",
         "flex:1 1 20px", 0,0,40,20, 40,0,60,20);
    pair("width:20px;height:100px;flex-direction:column",
         "flex:1 1 20px;min-height:40px;max-height:30px", "flex:1 1 20px",
         0,0,20,40, 0,40,20,60);
}
/* The deficit times the sum of scaled shrink weights exceeds UINT64_MAX.
 * Equal weights cancel in the reference calculation. */
static void large_shrink_weights(const char *factor) {
    enum { count = 50, extent = 32767 * 3 };
    char html[8192] = "<div style='display:flex;width:32767px;height:5px'>";
    size_t used = strlen(html);
    for (int i = 0; i < count; ++i) {
        int n = snprintf(html + used, sizeof html - used,
            "<div id=n%d style='flex:0 %s 1000%%;min-width:0;background:#aa0000'></div>", i, factor);
        assert(n > 0 && (size_t)n < sizeof html - used);
        used += (size_t)n;
    }
    assert(used + sizeof "</div>" <= sizeof html);
    strcpy(html + used, "</div>");
    sb_view *v = page(html);
    assert(!sb_view_set_zoom(v, 300));
    int cursor = 0;
    /* Snap the remaining width directly to get the physical midpoint. */
    for (int i = 0; i < count; ++i) {
        char id[16];
        snprintf(id, sizeof id, "n%d", i);
        const sb_command *c = fill(v, id);
        int end = (extent * (i + 1) + count / 2) / count;
        assert(c->x == cursor && c->w == end - cursor);
        cursor = end;
    }
    assert(cursor == extent);
    size_t previous = v->used;
    const sb_command *commands = v->layout.commands;
    v->limits.commands = 25;
    assert(sb_view_layout(v, 150) == -1);
    assert(v->layout.commands == commands && v->used == previous && v->layout.width == 160);
    sb_view_destroy(v);
}
int main(void) {
    /* Basis 20px and 30% with a 10px gap leave 40px. Grow 1:3. */
    pair("width:100px;height:20px;gap:10px", "flex-basis:20px;flex-grow:1;flex-shrink:1",
         "flex-basis:30%;flex-grow:3;flex-shrink:1",
         0,0,30,20, 40,0,60,20);
    /* Default shrink weights are proportional to base sizes: 80:40. */
    pair("width:90px;height:20px", "flex-basis:80px", "flex-basis:40px",
         0,0,60,20, 60,0,30,20);
    /* 80*1 and 40*2 have equal scaled shrink factors. */
    pair("width:90px;height:20px", "flex-basis:80px;flex-shrink:1", "flex-basis:40px;flex-shrink:2",
         0,0,65,20, 65,0,25,20);
    /* Freeze the first at 70px, then shrink the second to 20px. */
    pair("width:90px;height:20px", "flex:0 1 80px;min-width:70px", "flex:0 1 40px",
         0,0,70,20, 70,0,20,20);
    /* Border-box basis includes padding and border, but not margins. */
    pair("width:130px;height:20px;gap:10px", "flex:0 0 50px;box-sizing:border-box;"
         "padding:5px;border:2px solid blue;margin-left:5px;margin-right:5px", "flex:0 0 50px",
         5,0,50,20, 70,0,50,20);
    /* Lines are formed from bases before grow is distributed. */
    pair("width:100px;gap:5px;flex-wrap:wrap;align-content:start", "flex:1 1 60px;height:10px",
         "flex:1 1 50px;height:10px", 0,0,100,10, 0,15,100,10);
    pair("width:100px;height:20px;gap:10px;flex-direction:row-reverse",
         "flex:0 0 20px", "flex:0 0 30%", 80,0,20,20, 40,0,30,20);
    /* A definite column main size resolves percentage bases vertically. */
    pair("width:20px;height:100px;gap:10px;flex-direction:column",
         "flex:1 1 20px", "flex:3 1 30%", 0,0,20,30, 0,40,20,60);
    pair("width:20px;height:90px;flex-direction:column", "flex-basis:80px", "flex-basis:40px",
         0,0,20,60, 0,60,20,30);
    pair("width:20px;height:90px;flex-direction:column", "flex:0 1 80px;min-height:70px",
         "flex:0 1 40px", 0,0,20,70, 0,70,20,20);
    repeated_freezes();
    indefinite_column_basis();
    automatic_content_minimums();
    maximum_clamps();
    pair("width:103px;height:20px;flex-direction:row-reverse", "flex:1", "flex:1",
         52,0,51,20, 0,0,52,20);
    pair("width:20px;height:103px;flex-direction:column", "flex:0 1 80px", "flex:0 1 80px",
         0,0,20,52, 0,52,20,51);
    large_shrink_weights("32767");
    large_shrink_weights("32766.9999");
    puts("flex basis and factor geometry passed");
    return 0;
}
