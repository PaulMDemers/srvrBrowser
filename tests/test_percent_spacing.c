#include "core/internal.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static const sb_command *fill(const sb_view *v, const char *id) {
    for (size_t n = 0; n < v->doc.count; ++n)
        if (!strcmp(v->doc.nodes[n].id, id))
            for (size_t i = 0; i < v->layout.count; ++i)
                if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL &&
                    v->layout.commands[i].color == 0xaa0000)
                    return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void rect(const sb_view *v, const char *id, int x, int y, int w, int h) {
    const sb_command *c = fill(v, id);
    assert(c->x == x && c->y == y && c->w == w && c->h == h);
}
static sb_view *page(const char *html, int width) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, width));
    return v;
}
static void block_margins(void) {
    /* Vertical percentages use the 200px containing width, not its height. */
    const char *html =
        "<div style='width:200px;height:100px;padding-top:1px'>"
        "<div id=a style='height:10px;margin:10% 20% 0 10%;background:#aa0000'></div></div>";
    sb_view *v = page(html, 240);
    rect(v, "a", 20, 21, 140, 10);
    assert(!sb_view_set_zoom(v, 200) && !sb_view_layout(v, 480));
    rect(v, "a", 40, 42, 280, 20);
    sb_view_destroy(v);
    /* A negative left margin expands an auto-width block. */
    html = "<div style='width:200px;margin-left:30px;padding-top:1px'>"
           "<div id=a style='height:10px;margin-left:-10%;margin-right:10%;"
           "background:#aa0000'></div></div>";
    v = page(html, 240);
    rect(v, "a", 10, 1, 200, 10);
    sb_view_destroy(v);
    /* Inherited percentages are resolved against the child's own container. */
    html =
        "<div style='width:200px'><div style='width:100px;margin-left:10%;padding-top:1px'>"
        "<div id=a style='margin-left:inherit;height:10px;background:#aa0000'></div></div></div>";
    v = page(html, 240);
    rect(v, "a", 30, 1, 90, 10);
    sb_view_destroy(v);
    /* Reflow changes the containing width and therefore both margins. */
    html =
        "<div id=a style='margin-left:10%;margin-right:20%;height:10px;background:#aa0000'></div>";
    v = page(html, 200);
    rect(v, "a", 20, 0, 140, 10);
    assert(!sb_view_layout(v, 100));
    rect(v, "a", 10, 0, 70, 10);
    sb_view_destroy(v);
}
static void flex_margins_and_gaps(void) {
    const char *html =
        "<div style='display:flex;width:100px;height:80px'>"
        "<div id=a "
        "style='width:20px;height:10px;margin-left:10%;margin-top:10%;background:#aa0000'></div>"
        "<div id=b style='width:20px;height:10px;background:#aa0000'></div></div>";
    sb_view *v = page(html, 160);
    rect(v, "a", 10, 10, 20, 10);
    rect(v, "b", 30, 0, 20, 10);
    sb_view_destroy(v);
    html = "<div style='display:flex;flex-direction:column;width:100px;height:80px'>"
           "<div id=a "
           "style='width:20px;height:10px;margin-left:10%;margin-top:10%;background:#aa0000'></div>"
           "<div id=b style='width:20px;height:10px;background:#aa0000'></div></div>";
    v = page(html, 160);
    rect(v, "a", 10, 10, 20, 10);
    rect(v, "b", 0, 20, 20, 10);
    sb_view_destroy(v);
    html = "<div style='display:flex;width:100px;height:80px;column-gap:20%'>"
           "<div id=a style='width:20px;height:10px;background:#aa0000'></div>"
           "<div id=b style='width:20px;height:10px;background:#aa0000'></div></div>";
    v = page(html, 160);
    rect(v, "a", 0, 0, 20, 10);
    rect(v, "b", 40, 0, 20, 10);
    sb_view_destroy(v);
    html = "<div style='display:flex;flex-direction:column;width:100px;height:100px;row-gap:10%'>"
           "<div id=a style='width:20px;height:20px;background:#aa0000'></div>"
           "<div id=b style='width:20px;height:20px;background:#aa0000'></div></div>";
    v = page(html, 160);
    rect(v, "a", 0, 0, 20, 20);
    rect(v, "b", 0, 30, 20, 20);
    sb_view_destroy(v);
    html = "<div "
           "style='display:flex;flex-wrap:wrap;align-content:flex-start;width:100px;height:100px;"
           "gap:10%'>"
           "<div id=a style='width:50px;height:10px;background:#aa0000'></div>"
           "<div id=b style='width:50px;height:10px;background:#aa0000'></div></div>";
    v = page(html, 160);
    rect(v, "a", 0, 0, 50, 10);
    rect(v, "b", 0, 20, 50, 10);
    sb_view_destroy(v);
    /* The gap uses the constrained content height, excluding padding and
     * borders. The item's top margin still uses the content width. */
    html = "<div style='display:flex;flex-direction:column;box-sizing:border-box;"
           "width:144px;height:140px;max-height:104px;padding:10px;border:2px solid red;"
           "gap:25% 5%'>"
           "<div id=a style='height:10px;margin-top:10%;background:#aa0000'></div>"
           "<div id=b style='height:10px;background:#aa0000'></div></div>";
    v = page(html, 200);
    rect(v, "a", 12, 24, 120, 10);
    rect(v, "b", 12, 54, 120, 10);
    sb_view_destroy(v);
}
static void grid_spacing(void) {
    const char *html =
        "<div style='display:grid;width:160px;grid-template-columns:80px 80px;"
        "grid-template-rows:60px;align-items:start'>"
        "<div id=a style='height:10px;margin-left:10%;margin-top:10%;background:#aa0000'></div>"
        "<div id=b "
        "style='height:10px;margin-left:10%;margin-top:10%;background:#aa0000'></div></div>";
    sb_view *v = page(html, 200);
    rect(v, "a", 8, 8, 72, 10);
    rect(v, "b", 88, 8, 72, 10);
    sb_view_destroy(v);
    html = "<div style='display:grid;width:100px;height:100px;grid-template-columns:40px 40px;"
           "grid-template-rows:20px 20px;gap:10%;align-content:start'>"
           "<div id=a style='height:20px;background:#aa0000'></div>"
           "<div id=b style='height:20px;background:#aa0000'></div>"
           "<div id=c style='height:20px;background:#aa0000'></div></div>";
    v = page(html, 160);
    rect(v, "a", 0, 0, 40, 20);
    rect(v, "b", 50, 0, 40, 20);
    rect(v, "c", 0, 30, 40, 20);
    assert(!sb_view_set_zoom(v, 200) && !sb_view_layout(v, 320));
    rect(v, "b", 100, 0, 80, 40);
    rect(v, "c", 0, 60, 80, 40);
    sb_view_destroy(v);
}
static void cyclic_gaps(void) {
    /* A percentage main-axis gap in an indefinite flex column is zero. */
    const char *html = "<div id=box style='display:flex;flex-direction:column;width:100px;"
                       "row-gap:25%;background:#aa0000'>"
                       "<div id=a style='height:20px;background:#aa0000'></div>"
                       "<div id=b style='height:20px;background:#aa0000'></div></div>";
    sb_view *v = page(html, 160);
    rect(v, "box", 0, 0, 100, 40);
    rect(v, "a", 0, 0, 100, 20);
    rect(v, "b", 0, 20, 100, 20);
    sb_view_destroy(v);

    /* Grid's intrinsic height excludes the cyclic gap, but layout uses 25%
     * of that 40px height, so the second row extends beyond the box. */
    html = "<div id=box style='display:grid;width:100px;grid-template-columns:100px;"
           "grid-template-rows:20px 20px;row-gap:25%;background:#aa0000'>"
           "<div id=a style='height:20px;background:#aa0000'></div>"
           "<div id=b style='height:20px;background:#aa0000'></div></div>";
    v = page(html, 160);
    rect(v, "box", 0, 0, 100, 40);
    rect(v, "a", 0, 0, 100, 20);
    rect(v, "b", 0, 30, 100, 20);
    sb_view_destroy(v);
}
static void positioned_and_float(void) {
    /* The containing block for absolute children is the padding box:
     * 100px content + 10px on each side = 120px, so 10% is 12px. */
    const char *html = "<div style='position:relative;width:100px;height:80px;padding:10px'>"
                       "<div id=a style='position:absolute;left:0;top:0;width:20px;height:10px;"
                       "margin-left:10%;margin-top:10%;background:#aa0000'></div></div>";
    sb_view *v = page(html, 160);
    rect(v, "a", 12, 12, 20, 10);
    sb_view_destroy(v);

    html = "<div style='width:100px;height:80px'>"
           "<div id=a style='float:left;width:20px;height:10px;margin-left:10%;"
           "margin-top:10%;background:#aa0000'></div></div>";
    v = page(html, 160);
    rect(v, "a", 10, 10, 20, 10);
    sb_view_destroy(v);
}
static void failed_resize(void) {
    const char *pages[] = {
        "<div id=a style='width:10px;height:10px;margin-left:-1000%;background:#aa0000'></div>",
        "<div style='display:flex;gap:1000%'>"
        "<div id=a style='flex:none;width:10px;height:10px;background:#aa0000'></div>"
        "<div style='flex:none;width:10px'></div></div>",
    };
    for (size_t i = 0; i < sizeof pages / sizeof pages[0]; ++i) {
        sb_view *v = page(pages[i], 100);
        size_t used = v->used;
        const sb_command *before = fill(v, "a");
        assert(sb_view_layout(v, INT_MAX) == -1 && *sb_view_error(v));
        assert(v->used == used && v->layout.width == 100 && fill(v, "a") == before);
        assert(!sb_view_layout(v, 200));
        rect(v, "a", i ? 0 : -2000, 0, 10, 10);
        sb_view_destroy(v);
    }
}
static void calculated_spacing(void) {
    /* The two 50.625px paddings add 101.25px, not 102px, to each axis. */
    const char *html =
        "<div style='width:285px;--p:15px'><div id=a style='width:23px;height:9px;"
        "padding:calc(12.5% + var(--p));background:#aa0000'></div></div>";
    sb_view *v = page(html, 340);
    rect(v, "a", 0, 0, 124, 110);
    assert(!sb_view_set_zoom(v, 200) && !sb_view_layout(v, 680));
    rect(v, "a", 0, 0, 249, 221);
    sb_view_destroy(v);

    /* A negative margin can grow a box. Negative calculated padding
     * clamps to zero. The 36.5px right margin snaps the far edge up. */
    html = "<div style='width:215px;padding-left:20px;--m:15px'>"
           "<div id=a style='margin:0 calc(10% + var(--m)) 0 calc(0% - 5px);"
           "padding:calc(1% - 10px);height:9px;background:#aa0000'></div></div>";
    v = page(html, 340);
    rect(v, "a", 15, 0, 184, 9);
    assert(!sb_view_set_zoom(v, 200) && !sb_view_layout(v, 680));
    rect(v, "a", 30, 0, 367, 18);
    sb_view_destroy(v);

    /* Inherited percentages take their basis from the new parent. */
    html = "<div style='width:200px'><div style='width:100px;padding-left:calc(10% + 5px);"
           "margin-left:calc(10% - 5px)'><div id=a style='margin-left:inherit;"
           "padding-left:inherit;width:10px;height:9px;background:#aa0000'></div></div></div>";
    v = page(html, 320);
    rect(v, "a", 45, 0, 25, 9);
    sb_view_destroy(v);

    html = "<div style='width:100px'><div id=a style='height:9px;background:#aa0000;"
           "margin-left:7px;margin-left:calc(2% + 1024px);padding:calc(-3px);"
           "padding-right:calc(2% + 4096px)'></div></div>";
    v = page(html, 320);
    rect(v, "a", 7, 0, 93, 9);
    sb_view_destroy(v);
}
static void calculated_gaps(void) {
    /* Cyclic measurement keeps the 10px term on both layouts. Only
     * grid resolves the percentage again against that measured height. */
    static const struct {
        const char *layout;
        int height, second_y;
    } cases[] = {
        {"display:grid;grid-template-rows:20px 20px", 50, 35},
        {"display:grid;grid-template-rows:auto auto", 50, 35},
        {"display:flex;flex-direction:column", 50, 30},
        {"display:grid;grid-template-rows:20px 20px;height:100px", 100, 40},
        {"display:flex;flex-direction:column;height:100px", 100, 40},
        {"display:grid;row-gap:calc(10px - 10%)", 50, 25},
        {"display:grid;row-gap:calc(2px - 20%)", 42, 20}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html,
            "<style>#g{width:100px;align-content:start;--p:10px;gap:calc(10%% + var(--p)) 0;"
            "background:#aa0000;%s}#g>div{width:20px;height:20px;background:#aa0000}</style>"
            "<div id=g><div></div><div id=b></div></div>", cases[i].layout);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html, 150);
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, 100 * z) && !sb_view_layout(v, 150 * z));
            rect(v, "g", 0, 0, 100 * z, cases[i].height * z);
            rect(v, "b", 0, cases[i].second_y * z, 20 * z, 20 * z);
        }
        sb_view_destroy(v);
    }
    const char *html =
        "<div style='gap:calc(10% + 10px)'><div id=g style='display:grid;"
        "grid-template-columns:20px 20px;width:max-content;gap:inherit;background:#aa0000'>"
        "<div style='height:10px'></div><div id=b style='height:10px;background:#aa0000'></div>"
        "</div></div>";
    sb_view *v = page(html, 150);
    rect(v, "g", 0, 0, 50, 10);
    rect(v, "b", 35, 0, 20, 10);
    sb_view_destroy(v);
}
int main(void) {
    calculated_gaps();
    calculated_spacing();
    block_margins();
    flex_margins_and_gaps();
    grid_spacing();
    cyclic_gaps();
    positioned_and_float();
    failed_resize();
    puts("percentage spacing geometry passed");
    return 0;
}
