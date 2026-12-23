#include "core/internal.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>

static sb_metrics metrics(void *context, int size, const char *text) {
    sb_metrics m = {(int)strlen(text) * 5, size == 20 ? 15 : 12, size == 20 ? 5 : 4};
    (void)context;
    return m;
}
static size_t find_link(const sb_view *v, const char *href) {
    size_t i;
    for (i = 1; i < v->doc.count; ++i)
        if (v->doc.nodes[i].href && !strcmp(v->doc.nodes[i].href, href))
            return i;
    assert(0 && "link not found");
    return 0;
}
int main(void) {
    const char *html = "<a href='#first'><span>one two</span></a>"
                       "<a href='second'> oversizedword</a>"
                       "<a href='hidden' style='display:none'>hidden</a>"
                       "<div id='a b'>target</div><a name='legacy'>old</a>"
                       "<div id='invisible' style='display:none'>hidden</div>";
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    size_t first, second, hidden;
    assert(v && sb_view_load_html(v, html, strlen(html)) == 0);
    assert(sb_view_layout(v, 30) == 0);
    first = find_link(v, "#first");
    second = find_link(v, "second");
    hidden = find_link(v, "hidden");
    assert(sb_view_link_at(v, 0, 0) == first);
    assert(sb_view_link_at(v, 0, 16) == first);
    assert(sb_view_link_at(v, 29, 32) == second);
    assert(sb_view_link_at(v, 30, 32) == 0);
    assert(sb_view_link_at(v, -1, 0) == 0);
    assert(sb_view_link_y(v, first) == 0 && sb_view_link_y(v, second) == 32);
    assert(sb_view_link_y(v, hidden) == -1);
    assert(!strcmp(sb_view_link_href(v, first), "#first"));
    assert(sb_view_link_href(v, 0) == NULL && sb_view_link_href(v, v->doc.count) == NULL);
    assert(sb_view_focused_link(v) == 0);
    assert(sb_view_focus_next(v, 0) == first);
    assert(sb_view_focus_next(v, 0) == second);
    assert(sb_view_focus_next(v, 0) == first);
    assert(sb_view_focus_next(v, 1) == second);
    assert(sb_view_focus_link(v, hidden) == -1 && sb_view_focused_link(v) == second);
    assert(sb_view_focus_link(v, 0) == 0 && sb_view_focused_link(v) == 0);
    assert(sb_view_focus_next(v, 1) == second);
    assert(sb_view_fragment_y(v, "#a%20b") == 48);
    assert(sb_view_fragment_y(v, "#legacy") == 64);
    assert(sb_view_fragment_y(v, "#invisible") == -1);
    assert(sb_view_fragment_y(v, "#missing") == -1);
    assert(sb_view_fragment_y(v, "#%00") == -1);
    assert(sb_view_fragment_y(v, "#") == 0 && sb_view_fragment_y(v, "#top") == 0);
    assert(sb_view_fragment_y(v, "#ToP") == 0 && sb_view_fragment_y(v, "#tox") == -1);
    assert(sb_view_fragment_y(v, "other#top") == -1);
    assert(sb_view_layout(v, 100) == 0);
    assert(sb_view_link_y(v, first) == 0 && sb_view_focused_link(v) == second);
    assert(sb_view_load_html(v, "<p>new</p>", 10) == 0);
    assert(sb_view_focused_link(v) == 0 && sb_view_link_href(v, second) == NULL);
    sb_view_destroy(v);
    {
        const char *page = "<div style='padding:4px'><a href='block' "
                           "style='display:block;background-color:#abcdef'>x</a>"
                           "<span id='empty'></span><br id='break'>next</div>";
        size_t block_link;
        v = sb_view_create(metrics, NULL, NULL);
        assert(v && sb_view_load_html(v, page, strlen(page)) == 0);
        assert(sb_view_layout(v, 40) == 0);
        block_link = find_link(v, "block");
        assert(sb_view_link_y(v, block_link) == 4);
        assert(sb_view_link_at(v, 4, 4) == block_link);
        assert(sb_view_link_at(v, 3, 4) == 0);
        assert(sb_view_link_at(v, 35, 4) == block_link);
        assert(sb_view_link_at(v, 36, 4) == 0);
        assert(sb_view_fragment_y(v, "#empty") == 20);
        assert(sb_view_fragment_y(v, "#break") == 20);
        sb_view_destroy(v);
    }
    {
        const char *page =
            "<section id='box' style='margin:7px auto; width:50%;"
            "border:2px solid #123456; padding:3px'><a href='#box'>test</a></section>";
        v = sb_view_create(metrics, NULL, NULL);
        assert(v && !sb_view_load_html(v, page, strlen(page)));
        assert(!sb_view_layout(v, 100));
        size_t link = find_link(v, "#box");
        assert(sb_view_fragment_y(v, "#box") == 7);
        assert(sb_view_link_y(v, link) == 12);
        assert(sb_view_link_at(v, 25, 12) == link && !sb_view_link_at(v, 24, 12));
        assert(!sb_view_layout(v, 200));
        assert(sb_view_link_at(v, 50, 12) == link && !sb_view_link_at(v, 25, 12));
        sb_view_destroy(v);
    }
    {
        const char *page = "<section id='percent' style='margin-top:9px;padding:10% 0 0 5%'>"
                           "<a href='percent-link'>text</a></section>";
        v = sb_view_create(metrics, NULL, NULL);
        assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 100));
        assert(sb_view_fragment_y(v, "#percent") == 9);
        assert(sb_view_link_y(v, find_link(v, "percent-link")) == 19);
        sb_view_destroy(v);
    }
    {
        const char *page = "<section id='asym' style='margin-top:9px;"
                           "padding:2px 5px 7px 11px; border:1px solid #123456'>"
                           "<a href='asym-link'>text</a></section>";
        v = sb_view_create(metrics, NULL, NULL);
        assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 120));
        assert(sb_view_fragment_y(v, "#asym") == 9);
        assert(sb_view_link_y(v, find_link(v, "asym-link")) == 12);
        sb_view_destroy(v);
    }
    {
        const char *page = "<section id='window' style='margin-top:9px; padding:3px;"
                           "height:13px; overflow:clip; border:2px solid #123456'>"
                           "<a href='first'>top</a><br><a href='missing'>buried</a></section>"
                           "<a href='last'>bottom</a>";
        v = sb_view_create(metrics, NULL, NULL);
        assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 120));
        assert(sb_view_fragment_y(v, "#window") == 9);
        first = find_link(v, "first");
        second = find_link(v, "last");
        hidden = find_link(v, "missing");
        /* Three pixels of lower padding remain visible below the content edge. */
        assert(sb_view_link_at(v, 5, 29) == first && !sb_view_link_at(v, 5, 30));
        assert(sb_view_link_at(v, 5, 32) == second);
        assert(sb_view_focus_next(v, 0) == first && sb_view_focus_next(v, 0) == second);
        assert(sb_view_link_y(v, hidden) == -1 && sb_view_focus_link(v, hidden) == -1);
        assert(!strcmp(sb_view_text(v), "top\nburied\nbottom"));
        assert(sb_view_caret_at(v, 5, 32) == strlen("top\nburied\n") + 1);
        assert(!sb_view_find(v, "buried", 0) && sb_view_find(v, "bottom", 0));
        assert(sb_view_selection_y(v) == 32);
        assert(!sb_view_set_zoom(v, 200) && sb_view_fragment_y(v, "#window") == 18);
        /* The test font has fixed 16-pixel lines. Doubling the box reveals the link. */
        assert(sb_view_link_y(v, hidden) == 44 && sb_view_find(v, "buried", 0));
        assert(!sb_view_focus_link(v, hidden));
        assert(!sb_view_set_zoom(v, 100) && sb_view_focused_link(v) == 0);
        assert(sb_view_selection_y(v) == -1);
        sb_view_destroy(v);
    }
    {
        /* The final visual command, not DOM order, owns the pointer. */
        sb_command commands[] = {{.op = SB_TEXT,
                                  .x = 0,
                                  .y = 0,
                                  .w = 5,
                                  .h = 16,
                                  .font_size = 16,
                                  .text = "a",
                                  .text_offset = 0,
                                  .link = 1},
                                 {.op = SB_FILL, .x = 0, .y = 0, .w = 5, .h = 16},
                                 {.op = SB_TEXT,
                                  .x = 0,
                                  .y = 0,
                                  .w = 5,
                                  .h = 16,
                                  .font_size = 16,
                                  .text = "b",
                                  .text_offset = 2,
                                  .link = 2}};
        size_t order[] = {0, 2, 1};
        int links[] = {0, 0, 0};
        sb_view synthetic = {0};
        synthetic.measure = metrics;
        synthetic.layout.width = 20;
        synthetic.layout.height = 20;
        synthetic.layout.commands = commands;
        synthetic.layout.count = 3;
        synthetic.layout.interactive_y = links;
        synthetic.layout.plain_text = "a b";
        synthetic.layout.text_length = 3;
        synthetic.layout.paint_order = order;
        assert(sb_view_link_at(&synthetic, 2, 2) == 0);
        assert(sb_view_caret_at(&synthetic, 2, 2) == SIZE_MAX);
        commands[1].op = SB_IMAGE;
        assert(sb_view_link_at(&synthetic, 2, 2) == 0);
        assert(sb_view_caret_at(&synthetic, 2, 2) == SIZE_MAX);
        commands[1].op = SB_FILL;
        commands[1].link = 2; /* A descendant background retains its link. */
        assert(sb_view_link_at(&synthetic, 2, 2) == 2);
        commands[1].link = 0;
        order[0] = 1;
        order[1] = 0;
        order[2] = 2;
        assert(sb_view_link_at(&synthetic, 2, 2) == 2);
        assert(sb_view_caret_at(&synthetic, 2, 2) == 2);
        order[1] = 2;
        order[2] = 0;
        assert(sb_view_link_at(&synthetic, 2, 2) == 1);
        assert(sb_view_caret_at(&synthetic, 2, 2) == 0);
        commands[0].link = 0;
        assert(sb_view_link_at(&synthetic, 2, 2) == 0);
        synthetic.layout.paint_order = NULL;
        assert(sb_view_link_at(&synthetic, 2, 2) == 2);
        {
            sb_command clipped[] = {{.op = SB_TEXT,
                                     .x = 0,
                                     .y = 0,
                                     .w = 5,
                                     .h = 16,
                                     .font_size = 16,
                                     .text = "a",
                                     .text_offset = 0,
                                     .link = 1},
                                    {.op = SB_PUSH_CLIP, .x = 0, .y = 0, .w = 1, .h = 16},
                                    {.op = SB_FILL, .x = 0, .y = 0, .w = 5, .h = 16},
                                    {.op = SB_POP_CLIP}};
            synthetic.layout.commands = clipped;
            synthetic.layout.count = 4;
            assert(sb_view_link_at(&synthetic, 2, 2) == 1);
            assert(sb_view_caret_at(&synthetic, 2, 2) == 0);
            assert(sb_view_link_at(&synthetic, 0, 2) == 0);
            assert(sb_view_caret_at(&synthetic, 0, 2) == SIZE_MAX);
        }
    }
    {
        sb_view synthetic = {0};
        sb_node nodes[3] = {0};
        sb_command commands[] = {
            {.op = SB_PUSH_CLIP, .x = 0, .y = INT_MIN, .w = 10, .h = 10, .node = 1,
             .clip_inset = INT_MAX},
            {.op = SB_POP_CLIP},
            {.op = SB_TEXT, .x = 0, .y = -3, .w = 5, .h = 1, .node = 2, .text = "x"}};
        sb_document doc = {.nodes = nodes, .count = 3};
        sb_layout layout = {.arena.view = &synthetic,
                            .commands = commands,
                            .count = 3,
                            .width = 10,
                            .height = 10,
                            .zoom = 100};
        synthetic.limits = sb_default_limits();
        assert(!sb_index_interactions(&layout, &doc));
        assert(layout.target_y[1] == 0 && layout.target_y[2] == 0);
        sb_release(&layout.arena);
    }
    {
        sb_view synthetic = {0};
        sb_command commands[] = {{.op = SB_TEXT,
                                  .x = 5,
                                  .y = -3,
                                  .w = 5,
                                  .h = 16,
                                  .font_size = 16,
                                  .text = "b",
                                  .text_offset = 2},
                                 {.op = SB_TEXT,
                                  .x = 0,
                                  .y = -3,
                                  .w = 5,
                                  .h = 16,
                                  .font_size = 16,
                                  .text = "a",
                                  .text_offset = 0}};
        synthetic.measure = metrics;
        synthetic.layout.width = 10;
        synthetic.layout.height = 20;
        synthetic.layout.commands = commands;
        synthetic.layout.count = 2;
        synthetic.layout.plain_text = "a b";
        synthetic.layout.text_length = 3;
        assert(sb_view_caret_at(&synthetic, 5, 0) == 2);
        assert(!sb_view_select(&synthetic, 2, 3));
        assert(sb_view_selection_y(&synthetic) == 0);
        assert(sb_view_text_y(&synthetic, 2) == 0);
        commands[0].fully_clipped = true;
        assert(sb_view_selection_y(&synthetic) == -1);
        assert(sb_view_text_y(&synthetic, 2) == -1);
    }
    puts("interaction checks passed");
    return 0;
}
