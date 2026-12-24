#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* One glyph is five pixels wide; the ink height equals the font size. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}

static sb_view *page(const char *html, int width) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, width));
    return v;
}

static const sb_command *text(const sb_view *v, const char *word) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && c->text && !strcmp(c->text, word)) return c;
    }
    assert(!"text run missing");
    return NULL;
}

static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"node missing");
    return 0;
}

static void lines(const char *declaration, int expected) {
    char html[512];
    int n = snprintf(html, sizeof html,
                     "<style>html,body,p{margin:0;padding:0}"
                     "p{font-size:20px;%s}</style><p>First<br>Second</p>", declaration);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = page(html, 200);
    assert(text(v, "Second")->y - text(v, "First")->y == expected);
    sb_view_destroy(v);
}

static void font_shorthand(void) {
    lines("font:10px/1 Ahem", 10);
    lines("font:italic small-caps 600 condensed 12px/1.5 Arial, sans-serif", 18);
    lines("font:normal normal normal bold 10pt / 24px system-ui", 24);
    lines("font:12px/1.5 聖書, serif", 18);
    lines("font:16px/2 monospace;font:bold 500 14px/1 serif", 32);
    lines("font:16px/2 monospace;font:italic oblique 14px/1 serif", 32);
    lines("font:16px/2 monospace;font:1001 14px/1 serif", 32);
    lines("font:16px/2 monospace;font:normal normal normal normal normal 14px/1 serif", 32);
    lines("line-height:45px;font:normal 12px 'Test Face', sans-serif", 12);
    lines("font:16px / 125% Times New Roman", 20);
    lines("font-size:24px!important;font:12px/1.5 serif", 36);
    lines("line-height:22px!important;font:12px/1.5 serif", 22);
    lines("font:10px/1 serif!important;line-height:30px", 10);
    lines("font:20px/1.5 Ahem; font:10px/1", 30);
    lines("font:20px/1.5 Ahem; font:10px/1 serif monospace", 30);
    lines("font:20px/1.5 Ahem; font:10px/1 sans-serif,", 30);
    lines("font:20px/1.5 Ahem; font:10px/inherit Family", 30);
    lines("font:20px/1.5 Ahem; font:10px//1 Family", 30);
    lines("--font:10px/2 serif;font:var(--font);font-size:14px", 28);
    lines("font:var(--missing,14px / 1.5 monospace)", 21);

    sb_view *v = page("<style>html,body,div{margin:0;padding:0}"
                      "body{font:20px/2 serif}#box{font:var(--type,12px/1.5 Ahem)}"
                      "#box.large{--type:120% / 30px 'Some Family',serif}"
                      "#box.bad{--type:10px/1}#box.reset{font:initial}"
                      "#box.parent{font:inherit}</style>"
                      "<div id=box>One<br><a href=next>Two</a></div>", 200);
    const char *classes[] = {"", "large", "bad", "reset", "parent", ""};
    const int sizes[] = {12, 24, 20, 16, 20, 12}, heights[] = {18, 30, 40, 16, 40, 18};
    size_t box = by_id(v, "box");
    for (int i = 0; i < 6; ++i) {
        if (i) assert(!sb_document_update(v, box, classes[i], NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            const sb_command *one = text(v, "One"), *two = text(v, "Two");
            assert(one->font_size == sizes[i] * z && two->font_size == sizes[i] * z);
            assert(two->y - one->y == heights[i] * z);
            assert(two->link && sb_view_link_at(v, two->x + 1, two->y + 1) == two->link);
        }
    }
    sb_view_destroy(v);
}

int main(void) {
    font_shorthand();
    lines("line-height:0", 0);
    lines("line-height:.5", 10);
    lines("line-height:1.5", 30);
    lines("line-height:25px", 25);
    lines("line-height:1.25em", 25);
    lines("line-height:125%", 25);
    lines("line-height:normal", 20);

    const char *inherit =
        "<style>html,body,p{margin:0;padding:0}html{font-size:16px}"
        "#factor{font-size:20px;line-height:1.5}"
        "#absolute{font-size:20px;line-height:1.5em}"
        "#rem{font-size:20px;line-height:2rem}"
        "span{font-size:10px}</style>"
        "<p id=factor><span id=f>Factor</span></p>"
        "<p id=absolute><span id=a>Absolute</span></p><p id=rem>Rem</p>";
    sb_view *v = page(inherit, 300);
    const sb_style *factor = &v->doc.nodes[by_id(v, "f")].style;
    const sb_style *absolute = &v->doc.nodes[by_id(v, "a")].style;
    const sb_style *rem = &v->doc.nodes[by_id(v, "rem")].style;
    assert(factor->line_kind == SB_LINE_NUMBER && factor->line_height == 1500);
    assert(absolute->line_kind == SB_LINE_LENGTH && absolute->line_height == 30000);
    assert(rem->line_kind == SB_LINE_LENGTH && rem->line_height == 32000);
    sb_view_destroy(v);

    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{font-size:20px;line-height:.5}</style><p>First<br>Second</p>", 200);
    assert(text(v, "First")->y == -5);
    assert(!sb_view_set_zoom(v, 150));
    assert(text(v, "First")->y == -7);
    assert(text(v, "Second")->y - text(v, "First")->y == 15);
    sb_view_destroy(v);

    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{font-size:20px;line-height:30px}</style><p>One<br><br>Two</p>", 200);
    assert(text(v, "Two")->y - text(v, "One")->y == 60);
    sb_view_destroy(v);

    v = page("<style>html,body,pre{margin:0;padding:0}"
             "pre{font-size:20px;line-height:30px}</style><pre>One\n\nTwo</pre>", 200);
    assert(text(v, "Two")->y - text(v, "One")->y == 60);
    sb_view_destroy(v);

    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{font-size:20px;line-height:30px}</style><p>One Two</p>", 20);
    assert(text(v, "Two")->y - text(v, "One")->y == 30);
    sb_view_destroy(v);

    /* The block strut governs short inline content; both fragments share a
     * baseline even when their font sizes and line heights differ. */
    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{font-size:20px;line-height:30px}"
             "span{font-size:10px;line-height:.5}</style>"
             "<p>Large<span>Small</span><br>Next</p>", 200);
    assert(text(v, "Large")->y + 20 == text(v, "Small")->y + 10);
    assert(text(v, "Next")->y - text(v, "Large")->y == 30);
    sb_view_destroy(v);

    /* C truncation splits odd positive and negative leading toward zero. */
    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{font-size:20px;line-height:25px}</style><p>One<br>Two</p>", 200);
    assert(text(v, "One")->y == 2 && text(v, "Two")->y == 27);
    sb_view_destroy(v);
    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{font-size:20px;line-height:15px}</style><p>One<br>Two</p>", 200);
    assert(text(v, "One")->y == -2 && text(v, "Two")->y == 13);
    sb_view_destroy(v);

    /* The generated list marker shares the first line's baseline even when
     * its ink extends beyond a line box shorter than the font. */
    v = page("<style>html,body,ul,li{margin:0;padding:0}"
             "li{font-size:20px;line-height:.5}</style><ul><li>Item<br>Next</li></ul>", 200);
    assert(text(v, "-")->y == text(v, "Item")->y);
    assert(text(v, "Next")->y - text(v, "Item")->y == 10);
    sb_view_destroy(v);

    /* Outer inline strut remains active inside a reset child and while a
     * word spans the recursion boundary. The next word wraps. */
    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{font-size:20px;line-height:20px}"
             "#outer{line-height:60px}#inner{line-height:20px}</style>"
             "<p><span id=outer><span id=inner>In</span></span>side Next</p>", 30);
    assert(text(v, "In")->y == 20 && text(v, "side")->y == 20);
    assert(text(v, "side")->x == text(v, "In")->x + text(v, "In")->w);
    assert(text(v, "Next")->y == 60);
    sb_view_destroy(v);

    /* The collapsed space retains its ancestor strut only if it is placed
     * on the line; wrapping discards the space and its contribution. */
    const char *space_html =
        "<style>html,body,p{margin:0;padding:0}"
        "p{font-size:20px;line-height:20px}"
        "#outer{line-height:60px}#inner{line-height:20px}</style>"
        "<p>A<span id=outer><span id=inner> </span></span>B</p>";
    v = page(space_html, 100);
    assert(text(v, "A")->y == 20 && text(v, "B")->y == 20);
    sb_view_destroy(v);
    v = page(space_html, 5);
    assert(text(v, "A")->y == 0 && text(v, "B")->y == 20);
    sb_view_destroy(v);

    /* A styled break contributes to its line; the following blank line
     * retains the enclosing inline's line height. */
    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{font-size:20px;line-height:20px}"
             "span{line-height:60px}br{line-height:60px}</style>"
             "<p><span>One<br><br>Two</span></p>", 200);
    assert(text(v, "One")->y == 20 && text(v, "Two")->y == 140);
    sb_view_destroy(v);

    /* No text or parent inline carries the break's large line height. */
    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{font-size:20px;line-height:20px}br{line-height:60px}</style>"
             "<p>One<br><br>Two</p>", 200);
    assert(text(v, "One")->y == 20 && text(v, "Two")->y == 120);
    sb_view_destroy(v);

    v = page("<style>html,body,pre{margin:0;padding:0}"
             "pre{font-size:20px;line-height:20px}span{line-height:60px}</style>"
             "<pre><span>One\n\nTwo</span></pre>", 200);
    assert(text(v, "One")->y == 20 && text(v, "Two")->y == 140);
    sb_view_destroy(v);

    /* Inline ancestor leading preserves the 18px control size. */
    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{font-size:20px;line-height:20px}span{line-height:60px}</style>"
             "<p>One<span><input id=check type=checkbox></span><br>Two</p>", 200);
    const sb_command *box = NULL;
    size_t check = by_id(v, "check");
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_CHECKBOX && v->layout.commands[i].node == check)
            box = &v->layout.commands[i];
    assert(box && box->w == 18 && box->h == 18);
    assert(text(v, "One")->y == 20 && box->y + box->h == text(v, "One")->y + 20);
    assert(text(v, "Two")->y == 60);
    sb_view_destroy(v);

    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{font-size:20px;line-height:30px}</style><p><a id=link href='#x'>Link</a></p>", 200);
    const sb_command *link = text(v, "Link");
    size_t target = by_id(v, "link");
    assert(sb_view_link_at(v, link->x + 1, link->y + 1) == target);
    assert(!sb_view_select(v, link->text_offset, link->text_offset + 4));
    assert(sb_view_selection_y(v) == link->y);
    sb_command *commands = v->layout.commands;
    size_t used = v->used;
    sb_limits limits = v->limits;
    v->limits.commands = 0;
    assert(sb_view_set_zoom(v, 150) == -1);
    assert(v->layout.commands == commands && v->used == used && sb_view_zoom(v) == 100);
    assert(sb_view_selection_y(v) == link->y);
    v->limits = limits;
    sb_view_destroy(v);
    puts("line height checks passed");
    return 0;
}
