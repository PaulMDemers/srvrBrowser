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
    assert(v->doc.nodes[a].style.flex == 1 && v->doc.nodes[b].style.flex == 2);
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
        assert(fb->y >= fa->y + fa->h);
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
        assert(fa->w == 0 && fb->w == 0 && fa->x == 0 && fb->x == 40);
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
