#include "core/internal.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>

static sb_metrics metrics(void *context, int size, const char *text) {
    (void)context;
    sb_metrics m = {(int)strlen(text) * 5, size == 20 ? 15 : 12, size == 20 ? 5 : 4};
    return m;
}
static sb_style style(sb_display display, int size) {
    sb_style s = {0};
    s.display = display; s.font_size = size; s.color = 0x123456;
    return s;
}
static void uniform_padding(sb_style *s, int value) {
    for (size_t i = 0; i < 4; ++i) s->padding[i] = value;
}
static void init_node(sb_node *n, const char *tag, const char *text, size_t parent,
                      size_t first, size_t next, sb_style s) {
    memset(n, 0, sizeof *n);
    n->tag = tag; n->text = text; n->parent = parent; n->first = first; n->next = next;
    n->style = s;
}
static void layout_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node nodes[9];
    sb_document d = {0};
    sb_layout l = {0};
    size_t i, texts = 0, fills = 0, pushes = 0, pops = 0;
    int y[8] = {0}, x[8] = {0};
    const char *strings[8] = {0};
    assert(v);
    init_node(&nodes[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&nodes[1], "div", "", 0, 2, 0, style(SB_BLOCK, 16));
    uniform_padding(&nodes[1].style, 2); nodes[1].style.has_background = true;
    nodes[1].style.background = 0xaabbcc;
    init_node(&nodes[2], NULL, "  aa ", 1, 0, 3, style(SB_INLINE, 16));
    init_node(&nodes[3], "span", "", 1, 4, 5, style(SB_INLINE, 20));
    nodes[3].style.has_background = true; nodes[3].style.background = 0xff0000;
    init_node(&nodes[4], NULL, "bb", 3, 0, 0, style(SB_INLINE, 20));
    init_node(&nodes[5], NULL, "cc d", 1, 0, 6, style(SB_INLINE, 16));
    init_node(&nodes[6], "br", "", 1, 0, 7, style(SB_INLINE, 16));
    init_node(&nodes[7], NULL, "z", 1, 0, 8, style(SB_INLINE, 16));
    init_node(&nodes[8], NULL, "hidden", 1, 0, 0, style(SB_NONE, 16));
    d.nodes = nodes; d.count = 9;
    l.arena.view = v; l.width = 29; /* content width 25 */
    assert(sb_build_layout(&l, &d) == 0);
    assert(l.height == 2 + 16 + 20 + 16 + 16 + 2);
    for (i = 0; i < l.count; ++i) {
        sb_command *c = &l.commands[i];
        if (c->op == SB_TEXT) {
            assert(texts < 8);
            strings[texts] = c->text; x[texts] = c->x; y[texts++] = c->y;
        } else if (c->op == SB_FILL) {
            if (c->node == 1) {
                assert(c->x == 0 && c->y == 0 && c->w == 29 && c->h == l.height);
            }
            ++fills;
        } else if (c->op == SB_PUSH_CLIP) ++pushes;
        else if (c->op == SB_POP_CLIP) ++pops;
    }
    assert(texts == 5 && fills == 2 && pushes == pops);
    assert(!strcmp(strings[0], "aa") && !strcmp(strings[1], "bb") &&
           !strcmp(strings[2], "cc") && !strcmp(strings[3], "d") && !strcmp(strings[4], "z"));
    assert(x[0] == 2 && x[1] == 2 && x[2] == 12 && x[3] == 2 && x[4] == 2);
    assert(y[0] == 2 && y[1] == 18 && y[2] == 21 && y[3] == 38 && y[4] == 54);
    sb_release(&l.arena);
    sb_view_destroy(v);
}
static void extended_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[12];
    sb_document d = {0}; sb_layout l = {0};
    size_t i, borders = 0, texts = 0;
    int div_fill = 0, pre_first = 0, pre_second = 0, dash = 0, number = 0;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "div", "", 0, 2, 3, style(SB_BLOCK, 16));
    n[1].style.width = -50; n[1].style.border_box = true;
    n[1].style.margin[0] = 3; n[1].style.margin[1] = n[1].style.margin[3] = SB_MARGIN_AUTO;
    n[1].style.margin[2] = 4; uniform_padding(&n[1].style, 5); n[1].style.border = 2;
    n[1].style.border_color = 0x112233; n[1].style.has_background = true;
    n[1].style.background = 0xabcdef;
    init_node(&n[2], NULL, "x", 1, 0, 0, style(SB_INLINE, 16));
    init_node(&n[3], "pre", "", 0, 4, 5, style(SB_BLOCK, 16));
    init_node(&n[4], NULL, " a  b\nc", 3, 0, 0, style(SB_INLINE, 16));
    n[4].style.pre = true;
    init_node(&n[5], "ul", "", 0, 6, 9, style(SB_BLOCK, 16));
    init_node(&n[6], "li", "", 5, 7, 8, style(SB_BLOCK, 16));
    init_node(&n[7], NULL, "one", 6, 0, 0, style(SB_INLINE, 16));
    init_node(&n[8], "li", "", 5, 0, 0, style(SB_BLOCK, 16));
    init_node(&n[9], "ol", "", 0, 10, 0, style(SB_BLOCK, 16));
    init_node(&n[10], "li", "", 9, 11, 0, style(SB_BLOCK, 16));
    init_node(&n[11], NULL, "last", 10, 0, 0, style(SB_INLINE, 16));
    d.nodes = n; d.count = 12; l.arena.view = v; l.width = 100;
    assert(sb_build_layout(&l, &d) == 0);
    for (i = 0; i < l.count; ++i) {
        sb_command *c = &l.commands[i];
        if (c->op == SB_FILL && c->node == 1 && c->color == 0xabcdef) {
            assert(c->x == 25 && c->y == 3 && c->w == 50 && c->h == 30); div_fill++;
        } else if (c->op == SB_FILL && c->node == 1 && c->color == 0x112233) borders++;
        if (c->op != SB_TEXT) continue;
        ++texts;
        if (c->node == 2) assert(c->x == 32 && c->y == 10);
        if (c->node == 4 && !strcmp(c->text, " a  b")) { assert(c->y == 37); pre_first++; }
        if (c->node == 4 && !strcmp(c->text, "c")) { assert(c->y == 53); pre_second++; }
        if ((c->node == 6 || c->node == 8) && !strcmp(c->text, "-")) { assert(c->x == 10); dash++; }
        if (c->node == 10 && !strcmp(c->text, "1.")) { assert(c->x == 5); number++; }
    }
    assert(div_fill == 1 && borders == 4 && pre_first == 1 && pre_second == 1);
    assert(dash == 2 && number == 1 && texts > 5);
    sb_release(&l.arena);
    /* A content-box max-width constrains the content before padding. */
    n[1].style.width = 0; n[1].style.max_width = 30; n[1].style.border_box = false;
    l = (sb_layout){0}; l.arena.view = v; l.width = 100;
    assert(sb_build_layout(&l, &d) == 0);
    for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_FILL &&
        l.commands[i].node == 1 && l.commands[i].color == 0xabcdef) {
        assert(l.commands[i].w == 44 && l.commands[i].x == 28); break;
    }
    assert(i < l.count);
    sb_release(&l.arena); sb_view_destroy(v);
}
static void list_wrapping_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[8]; sb_document d = {0}; sb_layout l = {0};
    size_t i; int first = 0, second = 0, one = 0, two = 0, three = 0;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "ol", "", 0, 2, 0, style(SB_BLOCK, 16));
    init_node(&n[2], "li", "", 1, 3, 4, style(SB_BLOCK, 16));
    init_node(&n[3], NULL, "one two", 2, 0, 0, style(SB_INLINE, 16));
    init_node(&n[4], "li", "", 1, 5, 0, style(SB_BLOCK, 16));
    init_node(&n[5], "p", "", 4, 6, 0, style(SB_BLOCK, 16));
    init_node(&n[6], NULL, "three", 5, 0, 0, style(SB_INLINE, 16));
    d.nodes = n; d.count = 7; l.arena.view = v; l.width = 50;
    assert(sb_build_layout(&l, &d) == 0 && l.height == 48);
    for (i = 0; i < l.count; ++i) {
        sb_command *c = &l.commands[i];
        if (c->op != SB_TEXT) continue;
        if (!strcmp(c->text, "1.")) { assert(c->x == 5 && c->y == 0); first++; }
        if (!strcmp(c->text, "2.")) { assert(c->x == 5 && c->y == 32); second++; }
        if (!strcmp(c->text, "one")) { assert(c->x == 20 && c->y == 0); one++; }
        if (!strcmp(c->text, "two")) { assert(c->x == 20 && c->y == 16); two++; }
        if (!strcmp(c->text, "three")) { assert(c->x == 20 && c->y == 32); three++; }
    }
    assert(first == 1 && second == 1 && one == 1 && two == 1 && three == 1);
    sb_release(&l.arena); sb_view_destroy(v);
}
static sb_metrics wide_markers(void *context, int size, const char *text) {
    sb_metrics m = metrics(context, size, text);
    size_t n = strlen(text);
    if (n >= 3 && text[n - 1] == '.') m.width = (int)n * 8;
    return m;
}
static void multi_digit_list_checks(void) {
    sb_view *v = sb_view_create(wide_markers, NULL, NULL);
    sb_node n[22]; sb_document d = {0}; sb_layout l = {0};
    size_t i; int found = 0;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "ol", "", 0, 2, 0, style(SB_BLOCK, 16));
    for (i = 0; i < 10; ++i) {
        size_t item = 2 + i * 2;
        init_node(&n[item], "li", "", 1, item + 1, i == 9 ? 0 : item + 2, style(SB_BLOCK, 16));
        init_node(&n[item + 1], NULL, "x", item, 0, 0, style(SB_INLINE, 16));
    }
    d.nodes = n; d.count = 22; l.arena.view = v; l.width = 100;
    assert(sb_build_layout(&l, &d) == 0 && l.height == 160);
    for (i = 0; i < l.count; ++i) {
        sb_command *c = &l.commands[i];
        if (c->op == SB_TEXT && !strcmp(c->text, "10.")) {
            assert(c->x == 0 && c->w == 24 && c->y == 144); found++;
        }
        if (c->op == SB_TEXT && c->node == 21) assert(c->x == 29 && c->y == 144);
    }
    assert(found == 1);
    sb_release(&l.arena); sb_view_destroy(v);
}
static void logical_text_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[13]; sb_document d = {0}; sb_layout narrow = {0}, wide = {0};
    const char *expected = "foo bar\n\nbaz\n  X\nY        Z\nitem";
    size_t i; int labels = 0, text_runs = 0;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "div", "", 0, 2, 8, style(SB_BLOCK, 16));
    init_node(&n[2], NULL, "foo ", 1, 0, 3, style(SB_INLINE, 16));
    init_node(&n[3], "span", "", 1, 4, 5, style(SB_INLINE, 16));
    init_node(&n[4], NULL, "bar", 3, 0, 0, style(SB_INLINE, 16));
    init_node(&n[5], "br", "", 1, 0, 6, style(SB_INLINE, 16));
    init_node(&n[6], "br", "", 1, 0, 7, style(SB_INLINE, 16));
    init_node(&n[7], NULL, "baz", 1, 0, 0, style(SB_INLINE, 16));
    init_node(&n[8], "pre", "", 0, 9, 10, style(SB_BLOCK, 16));
    init_node(&n[9], NULL, "  X\nY\tZ", 8, 0, 0, style(SB_INLINE, 16));
    n[9].style.pre = true;
    init_node(&n[10], "ul", "", 0, 11, 0, style(SB_BLOCK, 16));
    init_node(&n[11], "li", "", 10, 12, 0, style(SB_BLOCK, 16));
    init_node(&n[12], NULL, "item", 11, 0, 0, style(SB_INLINE, 16));
    d.nodes = n; d.count = 13; narrow.arena.view = wide.arena.view = v;
    narrow.width = 20; wide.width = 100;
    assert(sb_build_layout(&narrow, &d) == 0 && sb_build_layout(&wide, &d) == 0);
    assert(!strcmp(narrow.plain_text, expected) && !strcmp(wide.plain_text, expected));
    assert(narrow.text_length == strlen(expected) && wide.text_length == narrow.text_length);
    for (i = 0; i < narrow.count; ++i) {
        const sb_command *c = &narrow.commands[i];
        if (c->op != SB_TEXT) continue;
        if (c->node == 11) { assert(c->text_offset == SIZE_MAX); ++labels; continue; }
        assert(c->text_offset != SIZE_MAX && c->text_offset + strlen(c->text) <= narrow.text_length);
        assert(!memcmp(narrow.plain_text + c->text_offset, c->text, strlen(c->text)));
        ++text_runs;
    }
    assert(labels == 1 && text_runs >= 7);
    sb_release(&narrow.arena); sb_release(&wide.arena); sb_view_destroy(v);
}
static void logical_image_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[2]; sb_document d = {0}; sb_layout l = {0};
    uint32_t pixel = 0; size_t i; int runs = 0;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "img", "", 0, 0, 0, style(SB_INLINE, 16));
    n[1].alt = "lost picture";
    d.nodes = n; d.count = 2; l.arena.view = v; l.width = 20;
    assert(sb_build_layout(&l, &d) == 0 && !strcmp(l.plain_text, "lost picture"));
    for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_TEXT) {
        sb_command *c = &l.commands[i];
        assert(c->text_offset != SIZE_MAX &&
               !memcmp(l.plain_text + c->text_offset, c->text, strlen(c->text)));
        ++runs;
    }
    assert(runs == 2);
    sb_release(&l.arena);
    n[1].pixels = &pixel; n[1].image_width = n[1].image_height = 1;
    l = (sb_layout){0}; l.arena.view = v; l.width = 20;
    assert(sb_build_layout(&l, &d) == 0 && l.text_length == 0 && !*l.plain_text);
    sb_release(&l.arena); sb_view_destroy(v);
}
static void image_space_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[9]; sb_document d = {0}; sb_layout l = {0};
    uint32_t pixel = 0; size_t i; int pass, spaces;
    const char *expected = " hello  world  Q tail";
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "img", "", 0, 0, 2, style(SB_INLINE, 16));
    init_node(&n[2], NULL, " hello ", 0, 0, 3, style(SB_INLINE, 16));
    init_node(&n[3], "img", "", 0, 0, 4, style(SB_INLINE, 16));
    init_node(&n[4], NULL, " world", 0, 0, 5, style(SB_INLINE, 16));
    init_node(&n[5], "span", "", 0, 6, 8, style(SB_INLINE, 16));
    init_node(&n[6], NULL, "  Q", 5, 0, 0, style(SB_INLINE, 16));
    n[6].style.pre = true;
    init_node(&n[7], NULL, " tail", 0, 0, 0, style(SB_INLINE, 16));
    init_node(&n[8], "img", "", 0, 0, 7, style(SB_INLINE, 16));
    n[1].pixels = n[3].pixels = n[8].pixels = &pixel;
    n[1].image_width = n[1].image_height = n[3].image_width = n[3].image_height =
        n[8].image_width = n[8].image_height = 1;
    d.nodes = n; d.count = 9;
    for (pass = 0; pass < 2; ++pass) {
        l = (sb_layout){0}; l.arena.view = v; l.width = pass ? 120 : 12;
        assert(sb_build_layout(&l, &d) == 0);
        assert(!strcmp(l.plain_text, expected));
        spaces = 0;
        for (i = 0; i < l.count; ++i) {
            sb_command *c = &l.commands[i];
            if (c->op != SB_TEXT) continue;
            assert(c->text_offset != SIZE_MAX && c->text_offset + strlen(c->text) <= l.text_length);
            assert(!memcmp(l.plain_text + c->text_offset, c->text, strlen(c->text)));
            if (!strcmp(c->text, " ")) ++spaces;
        }
        if (pass) assert(spaces >= 3);
        sb_release(&l.arena);
    }
    sb_view_destroy(v);
}
static void pre_boundary_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[5]; sb_document d = {0}; sb_layout l = {0}; size_t i; int found = 0;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], NULL, "hello ", 0, 0, 2, style(SB_INLINE, 16));
    init_node(&n[2], "span", "", 0, 3, 4, style(SB_INLINE, 16));
    init_node(&n[3], NULL, "  ", 2, 0, 0, style(SB_INLINE, 16));
    n[3].style.pre = true;
    init_node(&n[4], NULL, "Q", 0, 0, 0, style(SB_INLINE, 16));
    d.nodes = n; d.count = 5; l.arena.view = v; l.width = 100;
    assert(sb_build_layout(&l, &d) == 0 && !strcmp(l.plain_text, "hello   Q"));
    for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_TEXT && l.commands[i].node == 3) {
        assert(l.commands[i].text_offset == 6); ++found;
    }
    assert(found == 1);
    sb_release(&l.arena); sb_view_destroy(v);
}
static void pre_wrap_boundary_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[4]; sb_document d = {0}; sb_layout l = {0};
    const char *values[] = {"there", "  there"};
    int variant, pass;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], NULL, "hello ", 0, 0, 2, style(SB_INLINE, 16));
    init_node(&n[2], "span", "", 0, 3, 0, style(SB_INLINE, 16));
    init_node(&n[3], NULL, "", 2, 0, 0, style(SB_INLINE, 16));
    n[3].style.pre = true; d.nodes = n; d.count = 4;
    for (variant = 0; variant < 2; ++variant) for (pass = 0; pass < 2; ++pass) {
        size_t i; int space = 0, pre = 0;
        n[3].text = values[variant];
        l = (sb_layout){0}; l.arena.view = v; l.width = pass ? 100 : 30;
        assert(sb_build_layout(&l, &d) == 0);
        assert(!strcmp(l.plain_text, variant ? "hello   there" : "hello there"));
        for (i = 0; i < l.count; ++i) {
            const sb_command *c = &l.commands[i];
            if (c->op != SB_TEXT) continue;
            assert(c->text_offset != SIZE_MAX &&
                   !memcmp(l.plain_text + c->text_offset, c->text, strlen(c->text)));
            if (c->node == 1 && !strcmp(c->text, " ")) ++space;
            if (c->node == 3) {
                assert(c->text_offset == 6 && c->x == (pass ? 30 : 0) && c->y == (pass ? 0 : 16));
                ++pre;
            }
        }
        assert(pre == 1 && space == pass);
        sb_release(&l.arena);
    }
    sb_view_destroy(v);
}
static sb_metrics zoom_metrics(void *context, int size, const char *text) {
    sb_metrics m = {(int)strlen(text) * size / 2, size * 3 / 4, size - size * 3 / 4};
    (void)context;
    return m;
}
static void zoom_checks(void) {
    sb_view *v = sb_view_create(zoom_metrics, NULL, NULL);
    sb_node n[7]; sb_document d = {0}; sb_layout l = {0};
    uint32_t pixel = 0; size_t i; int pass;
    const int zooms[] = {50, 100, 125, 150, 300};
    const int xs[] = {2, 4, 5, 6, 12}, ys[] = {2, 3, 4, 5, 9};
    const int widths[] = {24, 46, 58, 70, 138}, edges[] = {2, 3, 4, 5, 9};
    const int sizes[] = {8, 16, 20, 24, 48};
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "div", "", 0, 2, 4, style(SB_BLOCK, 16));
    n[1].style.width = 40; uniform_padding(&n[1].style, 2); n[1].style.border = 1;
    n[1].style.margin[0] = 3; n[1].style.margin[3] = 4;
    n[1].style.has_background = true; n[1].style.background = 0xabcdef;
    init_node(&n[2], NULL, "x", 1, 0, 3, style(SB_INLINE, 16));
    init_node(&n[3], "img", "", 1, 0, 0, style(SB_INLINE, 16));
    n[3].pixels = &pixel; n[3].image_width = 4; n[3].image_height = 3;
    init_node(&n[4], "ul", "", 0, 5, 0, style(SB_BLOCK, 16));
    init_node(&n[5], "li", "", 4, 6, 0, style(SB_BLOCK, 16));
    init_node(&n[6], NULL, "z", 5, 0, 0, style(SB_INLINE, 16));
    d.nodes = n; d.count = 7;
    for (pass = 0; pass < 5; ++pass) {
        int found_fill = 0, found_text = 0, found_image = 0, found_list = 0;
        l = (sb_layout){0}; l.arena.view = v; l.width = 200; l.zoom = zooms[pass];
        assert(sb_build_layout(&l, &d) == 0);
        assert(!strcmp(l.plain_text, "x\nz"));
        for (i = 0; i < l.count; ++i) {
            const sb_command *c = &l.commands[i];
            if (c->op == SB_FILL && c->node == 1 && c->color == 0xabcdef) {
                assert(c->x == xs[pass] && c->y == ys[pass] && c->w == widths[pass]);
                ++found_fill;
            }
            if (c->op == SB_TEXT && c->node == 2) {
                assert(c->font_size == sizes[pass] && c->x == xs[pass] + edges[pass] &&
                       c->y == ys[pass] + edges[pass]); ++found_text;
            }
            if (c->op == SB_IMAGE) {
                assert(c->w == sb_scaled(&l, 4) && c->h == sb_scaled(&l, 3)); ++found_image;
            }
            if (c->op == SB_TEXT && c->node == 6) {
                assert(c->x == sb_scaled(&l, 20) && c->font_size == sizes[pass]); ++found_list;
            }
        }
        assert(found_fill && found_text && found_image && found_list);
        sb_release(&l.arena);
    }
    /* Percentages use the actual layout width, not a zoomed viewport. */
    n[1].style.width = -50; n[1].style.border_box = true;
    for (pass = 0; pass < 2; ++pass) {
        l = (sb_layout){0}; l.arena.view = v; l.width = pass ? 160 : 200; l.zoom = 150;
        assert(sb_build_layout(&l, &d) == 0);
        for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_FILL &&
            l.commands[i].node == 1 && l.commands[i].color == 0xabcdef) {
            assert(l.commands[i].w == (pass ? 80 : 100)); break;
        }
        assert(i < l.count); sb_release(&l.arena);
    }
    /* Pixel max-width scales but percentage max-width remains viewport-relative. */
    n[1].style.width = 0; n[1].style.max_width = 40;
    l = (sb_layout){0}; l.arena.view = v; l.width = 200; l.zoom = 150;
    assert(sb_build_layout(&l, &d) == 0);
    for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_FILL &&
        l.commands[i].node == 1 && l.commands[i].color == 0xabcdef) {
        assert(l.commands[i].w == 60); break;
    }
    assert(i < l.count); sb_release(&l.arena);
    n[1].style.max_width = -25;
    l = (sb_layout){0}; l.arena.view = v; l.width = 200; l.zoom = 150;
    assert(sb_build_layout(&l, &d) == 0);
    for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_FILL &&
        l.commands[i].node == 1 && l.commands[i].color == 0xabcdef) {
        assert(l.commands[i].w == 50); break;
    }
    assert(i < l.count); sb_release(&l.arena);
    n[1].style.width = INT_MAX; n[1].style.max_width = 0; n[1].style.border_box = false;
    l = (sb_layout){0}; l.arena.view = v; l.width = 200; l.zoom = 150;
    assert(sb_build_layout(&l, &d) == -1 && *sb_view_error(v));
    sb_release(&l.arena); sb_view_destroy(v);
}
static sb_metrics unicode_metrics(void *context, int size, const char *text) {
    int count = 0; const unsigned char *s = (const unsigned char *)text;
    (void)context; (void)size;
    while (*s) { if ((*s & 0xc0) != 0x80) ++count; ++s; }
    return (sb_metrics){count * 10, 12, 4};
}
static void unicode_case(const char *const *parts, const int *ys, size_t count, int width) {
    sb_view *v = sb_view_create(unicode_metrics, NULL, NULL);
    sb_node n[12]; sb_document d = {0}; sb_layout l = {0};
    size_t i; int seen = 0;
    assert(v && count <= 10);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    for (i = 0; i < count; ++i)
        init_node(&n[i + 1], NULL, parts[i], 0, 0, i + 1 == count ? 0 : i + 2,
                  style(SB_INLINE, 16));
    d.nodes = n; d.count = count + 1; l.arena.view = v; l.width = width;
    assert(sb_build_layout(&l, &d) == 0);
    for (i = 0; i < l.count; ++i) {
        const sb_command *c = &l.commands[i];
        if (c->op != SB_TEXT) continue;
        assert(c->node >= 1 && c->node <= count && c->y == ys[c->node - 1]);
        assert(c->text_offset != SIZE_MAX &&
               !memcmp(l.plain_text + c->text_offset, c->text, strlen(c->text)));
        ++seen;
    }
    assert((size_t)seen == count);
    sb_release(&l.arena); sb_view_destroy(v);
}
static void unicode_break_checks(void) {
    const char *words[] = {"你", "好", "世", "界"};
    const int narrow[] = {0, 0, 16, 16}, wide[] = {0, 0, 0, 0};
    const char *punctuation[] = {"你", "（", "好", "）", "界"};
    const int punct_y[] = {0, 16, 16, 16, 32};
    const char *marks[] = {"你", "\xcc\x81", "好", "\xef\xb8\x8f", "界"};
    const int mark_y[] = {0, 0, 16, 16, 32};
    const char *join[] = {"你", "\xe2\x80\x8d", "好", "界"};
    const int join_y[] = {0, 0, 0, 16};
    const char *kana[] = {"あ", "っ", "た"};
    const int kana_y[] = {0, 0, 16};
    unicode_case(words, narrow, 4, 20); unicode_case(words, wide, 4, 100);
    unicode_case(punctuation, punct_y, 5, 30);
    unicode_case(marks, mark_y, 5, 20);
    unicode_case(join, join_y, 4, 20);
    unicode_case(kana, kana_y, 3, 20);
    {
        const char *html = "<p>你<span>好</span>世界</p>";
        sb_view *v = sb_view_create(unicode_metrics, NULL, NULL);
        size_t i; int texts = 0;
        assert(v && sb_view_load_html(v, html, strlen(html)) == 0 && sb_view_layout(v, 20) == 0);
        assert(!strcmp(v->layout.plain_text, "你好世界"));
        for (i = 0; i < v->layout.count; ++i) if (v->layout.commands[i].op == SB_TEXT) {
            const sb_command *c = &v->layout.commands[i];
            assert(c->y == (texts < 2 ? 0 : 16));
            assert(c->text_offset == (size_t)texts * 3); ++texts;
        }
        assert(texts == 4); sb_view_destroy(v);
    }
    {
        sb_view *v = sb_view_create(unicode_metrics, NULL, NULL);
        sb_node n[2]; sb_document d = {0}; sb_layout l = {0}; size_t i; int runs = 0;
        assert(v);
        init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
        init_node(&n[1], NULL, "你好世界", 0, 0, 0, style(SB_INLINE, 16));
        n[1].style.pre = true; d.nodes = n; d.count = 2; l.arena.view = v; l.width = 10;
        assert(sb_build_layout(&l, &d) == 0);
        for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_TEXT) {
            assert(!strcmp(l.commands[i].text, "你好世界") && l.commands[i].y == 0); ++runs;
        }
        assert(runs == 1); sb_release(&l.arena); sb_view_destroy(v);
    }
    {
        const char *latin[] = {"abcdefgh"}; const int y[] = {0};
        unicode_case(latin, y, 1, 10);
    }
}
static void responsive_image_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[2]; sb_document d = {0}; sb_layout l = {0}; uint32_t pixel = 0;
    size_t i; int pass;
    struct image_case { int width, height, max_width, max_height, zoom, iw, ih; bool border_box; } cases[] = {
        {100,0,0,0,100,100,50,false}, {-50,0,0,0,100,100,50,false},
        {100,0,0,0,150,150,75,false}, {0,0,-25,0,100,50,25,false},
        {0,0,0,50,100,100,50,false}, {0,60,0,0,100,120,60,false},
        {120,80,90,70,100,90,70,false}, {0,100,90,80,100,90,80,false},
        {120,0,90,35,100,90,35,false}, {0,100,90,0,100,90,100,false},
        {INT_MIN,0,0,0,100,0,0,false},
        {100,0,0,0,100,86,43,true}
    };
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "img", "", 0, 0, 0, style(SB_INLINE, 16));
    n[1].pixels = &pixel; n[1].image_width = 400; n[1].image_height = 200;
    d.nodes = n; d.count = 2;
    for (pass = 0; pass < (int)(sizeof cases / sizeof cases[0]); ++pass) {
        n[1].style.width = cases[pass].width; n[1].style.height = cases[pass].height;
        n[1].style.max_width = cases[pass].max_width; n[1].style.max_height = cases[pass].max_height;
        n[1].style.border_box = cases[pass].border_box;
        uniform_padding(&n[1].style, cases[pass].border_box ? 5 : 0);
        n[1].style.border = cases[pass].border_box ? 2 : 0;
        l = (sb_layout){0}; l.arena.view = v; l.width = 200; l.zoom = cases[pass].zoom;
        assert(sb_build_layout(&l, &d) == 0);
        for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_IMAGE) {
            assert(l.commands[i].w == cases[pass].iw && l.commands[i].h == cases[pass].ih); break;
        }
        assert(i < l.count); sb_release(&l.arena);
    }
    n[1].style = style(SB_BLOCK, 16); n[1].style.width = 100;
    uniform_padding(&n[1].style, 4); n[1].style.border = 1;
    n[1].style.margin[0] = 3; n[1].style.margin[2] = 4;
    n[1].style.margin[1] = n[1].style.margin[3] = SB_MARGIN_AUTO;
    n[1].style.has_background = true; n[1].style.background = 0xabc123;
    l = (sb_layout){0}; l.arena.view = v; l.width = 200;
    assert(sb_build_layout(&l, &d) == 0 && l.height == 67);
    for (i = 0; i < l.count; ++i) {
        sb_command *c = &l.commands[i];
        if (c->op == SB_FILL && c->node == 1 && c->color == 0xabc123)
            assert(c->x == 45 && c->y == 3 && c->w == 110 && c->h == 60);
        if (c->op == SB_IMAGE) assert(c->x == 50 && c->y == 8 && c->w == 100 && c->h == 50);
    }
    sb_release(&l.arena);
    n[1].style = style(SB_BLOCK, 16); n[1].image_width = 4; n[1].image_height = 2;
    l = (sb_layout){0}; l.arena.view = v; l.width = 200;
    assert(sb_build_layout(&l, &d) == 0 && l.height == 2);
    sb_release(&l.arena);
    n[1].image_width = INT_MAX; n[1].image_height = 1; n[1].style.height = INT_MAX;
    l = (sb_layout){0}; l.arena.view = v; l.width = 200;
    assert(sb_build_layout(&l, &d) == -1 && *sb_view_error(v));
    sb_release(&l.arena); sb_view_destroy(v);
}
static void inline_image_box_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[4]; sb_document d = {0}; sb_layout l = {0}; uint32_t pixel = 0;
    int pass;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "a", "", 0, 2, 3, style(SB_INLINE, 16)); n[1].href = "next";
    init_node(&n[2], "img", "", 1, 0, 0, style(SB_INLINE, 16));
    n[2].pixels = &pixel; n[2].image_width = 4; n[2].image_height = 2;
    n[2].style.width = 20; n[2].style.height = 12; n[2].style.border_box = true;
    uniform_padding(&n[2].style, 2); n[2].style.border = 1; n[2].style.border_color = 0x123456;
    n[2].style.has_background = true; n[2].style.background = 0xaabbcc;
    n[2].style.margin[0] = 2; n[2].style.margin[1] = 3;
    n[2].style.margin[2] = 4; n[2].style.margin[3] = 5;
    init_node(&n[3], NULL, "z", 0, 0, 0, style(SB_INLINE, 16));
    d.nodes = n; d.count = 4;
    for (pass = 0; pass < 3; ++pass) {
        size_t i; int bg = 0, borders = 0, image = 0, text = 0;
        l = (sb_layout){0}; l.arena.view = v; l.width = pass == 2 ? 30 : 100;
        l.zoom = pass == 1 ? 125 : 100;
        assert(sb_build_layout(&l, &d) == 0);
        assert(sb_index_interactions(&l, &d) == 0);
        for (i = 0; i < l.count; ++i) {
            const sb_command *c = &l.commands[i];
            if (c->op == SB_FILL && c->node == 2 && c->color == 0xaabbcc) {
                assert(c->x == (pass == 1 ? 6 : 5) && c->y == (pass == 1 ? 3 : 2));
                assert(c->w == (pass == 1 ? 25 : 20) && c->h == (pass == 1 ? 15 : 12));
                assert(c->link == 1); ++bg;
            } else if (c->op == SB_FILL && c->node == 2 && c->color == 0x123456) ++borders;
            if (c->op == SB_IMAGE) {
                assert(c->x == (pass == 1 ? 10 : 8) && c->y == (pass == 1 ? 7 : 5));
                assert(c->w == (pass == 1 ? 17 : 14) && c->h == (pass == 1 ? 7 : 6));
                assert(c->link == 1); ++image;
            }
            if (c->op == SB_TEXT && c->node == 3) {
                assert(c->x == (pass == 2 ? 0 : pass == 1 ? 35 : 28));
                assert(c->y == (pass == 2 ? 22 : pass == 1 ? 8 : 6)); ++text;
            }
        }
        assert(bg == 1 && borders == 4 && image == 1 && text == 1);
        v->layout = l; v->doc = d;
        assert(sb_view_link_at(v, pass == 1 ? 7 : 6, pass == 1 ? 5 : 4) == 1);
        assert(sb_view_link_at(v, 0, 1) == 0);
        v->layout = (sb_layout){0}; v->doc = (sb_document){0};
        sb_release(&l.arena);
    }
    n[2].style.margin[0] = -2;
    l = (sb_layout){0}; l.arena.view = v; l.width = 100; v->error = NULL;
    assert(!sb_build_layout(&l, &d));
    int found = 0;
    for (size_t i = 0; i < l.count; ++i)
        if (l.commands[i].op == SB_IMAGE) {
            assert(l.commands[i].x == 8 && l.commands[i].y == 1);
            ++found;
        }
    assert(found == 1);
    sb_release(&l.arena);
    n[2].style.margin[0] = 0; n[2].style.margin[3] = INT_MAX;
    l = (sb_layout){0}; l.arena.view = v; l.width = 100; v->error = NULL;
    assert(sb_build_layout(&l, &d) == -1 && *sb_view_error(v)); sb_release(&l.arena);
    sb_view_destroy(v);
}
static void block_clip_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[5]; sb_document d = {0}; sb_layout l = {0}; size_t i; int pass;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "div", "", 0, 2, 0, style(SB_BLOCK, 16));
    uniform_padding(&n[1].style, 3); n[1].style.border = 1; n[1].style.height = 12;
    n[1].style.has_background = true; n[1].style.background = 0x123abc;
    init_node(&n[2], NULL, "a", 1, 0, 3, style(SB_INLINE, 16));
    init_node(&n[3], "br", "", 1, 0, 4, style(SB_INLINE, 16));
    init_node(&n[4], NULL, "b", 1, 0, 0, style(SB_INLINE, 16));
    d.nodes = n; d.count = 5;
    for (pass = 0; pass < 5; ++pass) {
        int expected_h = pass == 2 ? 12 : pass == 3 ? 18 : pass == 4 ? 32 : 20;
        n[1].style.clip_overflow = pass == 1 || pass == 4;
        n[1].style.border_box = pass == 2;
        n[1].style.height = pass == 3 ? 0 : 12;
        n[1].style.max_height = pass == 3 ? 10 : 0;
        l = (sb_layout){0}; l.arena.view = v; l.width = 100; l.zoom = pass == 4 ? 150 : 100;
        assert(sb_build_layout(&l, &d) == 0 && l.height == expected_h);
        for (i = 0; i < l.count; ++i) {
            sb_command *c = &l.commands[i];
            if (c->op == SB_PUSH_CLIP && c->node == 1) {
                assert(c->x == (pass == 1 ? 1 : pass == 4 ? 2 : 4) &&
                       c->y == (pass == 1 ? 1 : pass == 4 ? 2 : 4));
                assert(c->w == (pass == 1 ? 98 : pass == 4 ? 96 : 92));
                assert(c->h == (pass == 1 ? 18 : pass == 2 ? 4 : pass == 3 ? 10 : pass == 4 ? 28 : 12));
            }
            if (c->op == SB_FILL && c->node == 1 && c->color == 0x123abc)
                assert(c->h == expected_h);
        }
        sb_release(&l.arena);
    }
    sb_view_destroy(v);
}
static void positioned_overlay_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[8]; sb_document d = {0}; sb_layout l = {0}; uint32_t pixel = 0;
    size_t i, figure_clip = SIZE_MAX, caption_first = SIZE_MAX, caption_after = 0;
    int caption_fill = 0, img = 0, shifted = 0, after = 0, layers = 0;
    sb_layer *layer;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "figure", "", 0, 2, 6, style(SB_BLOCK, 16));
    n[1].style.position = SB_RELATIVE; uniform_padding(&n[1].style, 4); n[1].style.border = 1;
    n[1].style.clip_overflow = true;
    init_node(&n[2], "img", "", 1, 0, 3, style(SB_BLOCK, 16));
    n[2].pixels = &pixel; n[2].image_width = 40; n[2].image_height = 20;
    init_node(&n[3], "figcaption", "", 1, 4, 0, style(SB_BLOCK, 16));
    n[3].style.position = SB_ABSOLUTE; n[3].style.inset_mask = 14;
    n[3].style.has_background = true; n[3].style.background = 0xabcdef; n[3].style.z_index = 2;
    init_node(&n[4], "div", "", 3, 5, 0, style(SB_BLOCK, 16));
    n[4].style.position = SB_RELATIVE; n[4].style.inset_mask = 9;
    n[4].style.inset[0] = -3; n[4].style.inset[3] = 2;
    init_node(&n[5], NULL, "caption", 4, 0, 0, style(SB_INLINE, 16));
    init_node(&n[6], "p", "", 0, 7, 0, style(SB_BLOCK, 16));
    init_node(&n[7], NULL, "after", 6, 0, 0, style(SB_INLINE, 16));
    d.nodes = n; d.count = 8; l.arena.view = v; l.width = 100;
    assert(sb_build_layout(&l, &d) == 0 && l.height == 46);
    assert(!strcmp(l.plain_text, "caption\nafter"));
    for (i = 0; i < l.count; ++i) {
        sb_command *c = &l.commands[i];
        if (c->op == SB_PUSH_CLIP && c->node == 1) figure_clip = i;
        if (c->op == SB_FILL && c->node == 3 && c->color == 0xabcdef) {
            assert(c->x == 1 && c->y == 13 && c->w == 98 && c->h == 16); caption_first = i; ++caption_fill;
        }
        if (c->op == SB_IMAGE && c->node == 2) { assert(c->x == 5 && c->y == 5); ++img; }
        if (c->op == SB_TEXT && c->node == 5) { assert(c->x == 3 && c->y == 10); ++shifted; }
        if (c->op == SB_TEXT && c->node == 7) { assert(c->y == 30); ++after; }
    }
    assert(caption_fill && img && shifted && after && figure_clip != SIZE_MAX);
    for (layer = l.layers; layer; layer = layer->next) {
        ++layers;
        if (layer->first == caption_first) {
            assert(layer->parent_clip == figure_clip && layer->z == 2);
            caption_after = layer->after;
        }
    }
    assert(layers == 3 && caption_after > caption_first && caption_after <= l.count);
    assert(l.commands[caption_after - 1].op == SB_POP_CLIP);
    assert(sb_order_layers(&l) == 0);
    sb_release(&l.arena); sb_view_destroy(v);
}
static void positioned_insets_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[4]; sb_document d = {0}; sb_layout l = {0}; uint32_t pixel = 0;
    size_t i; int pass;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "div", "", 0, 2, 0, style(SB_BLOCK, 16));
    n[1].style.height = 50;
    init_node(&n[2], "div", "", 1, 3, 0, style(SB_BLOCK, 16));
    n[2].style.position = SB_ABSOLUTE; n[2].style.width = 20; n[2].style.height = 10;
    n[2].style.inset_mask = 3; n[2].style.inset[0] = 10; n[2].style.inset[1] = 5;
    n[2].style.margin[1] = 3; n[2].style.has_background = true; n[2].style.background = 0xabcdef;
    init_node(&n[3], NULL, "a", 2, 0, 0, style(SB_INLINE, 16));
    d.nodes = n; d.count = 4;
    for (pass = 0; pass < 2; ++pass) {
        int found = 0;
        l = (sb_layout){0}; l.arena.view = v; l.width = 100; l.zoom = pass ? 150 : 100;
        assert(sb_build_layout(&l, &d) == 0);
        assert(l.height == (pass ? 75 : 50));
        for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_FILL &&
            l.commands[i].node == 2 && l.commands[i].color == 0xabcdef) {
            assert(l.commands[i].x == (pass ? 57 : 72) && l.commands[i].y == (pass ? 15 : 10));
            assert(l.commands[i].w == (pass ? 30 : 20) && l.commands[i].h == (pass ? 15 : 10)); ++found;
        }
        assert(found == 1); sb_release(&l.arena);
    }
    n[2].style.width = -50; n[2].style.inset_mask = 11;
    n[2].style.inset[3] = n[2].style.inset[1] = 10;
    n[2].style.margin[1] = n[2].style.margin[3] = SB_MARGIN_AUTO;
    for (pass = 0; pass < 2; ++pass) {
        l = (sb_layout){0}; l.arena.view = v; l.width = 100; l.zoom = pass ? 150 : 100;
        assert(sb_build_layout(&l, &d) == 0);
        for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_FILL &&
            l.commands[i].node == 2 && l.commands[i].color == 0xabcdef) {
            assert(l.commands[i].x == 25 && l.commands[i].w == 50 &&
                   l.commands[i].y == (pass ? 15 : 10)); break;
        }
        assert(i < l.count); sb_release(&l.arena);
    }
    n[2].style.width = 0; n[2].style.max_width = -50;
    n[2].style.margin[1] = n[2].style.margin[3] = 0;
    l = (sb_layout){0}; l.arena.view = v; l.width = 100;
    assert(sb_build_layout(&l, &d) == 0);
    for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_FILL &&
        l.commands[i].node == 2 && l.commands[i].color == 0xabcdef) {
        assert(l.commands[i].x == 10 && l.commands[i].w == 50); break;
    }
    assert(i < l.count); sb_release(&l.arena);
    n[2].style.width = 20; n[2].style.max_width = 0; n[2].style.inset_mask = 9;
    n[2].style.inset[3] = -10; n[2].style.inset[0] = -3;
    n[2].style.margin[1] = n[2].style.margin[3] = 0;
    l = (sb_layout){0}; l.arena.view = v; l.width = 100;
    assert(sb_build_layout(&l, &d) == 0);
    for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_FILL &&
        l.commands[i].node == 2 && l.commands[i].color == 0xabcdef) {
        assert(l.commands[i].x == -10 && l.commands[i].y == -3); break;
    }
    assert(i < l.count); sb_release(&l.arena);
    n[2].tag = "img"; n[2].pixels = &pixel; n[2].image_width = 4; n[2].image_height = 2;
    n[2].first = 0; n[2].style.height = 0; n[2].style.margin[1] = 0;
    n[2].style.inset_mask = 6; n[2].style.inset[1] = n[2].style.inset[2] = 0;
    l = (sb_layout){0}; l.arena.view = v; l.width = 100;
    assert(sb_build_layout(&l, &d) == 0 && l.height == 50);
    for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_IMAGE) {
        assert(l.commands[i].x == 80 && l.commands[i].y == 40 &&
               l.commands[i].w == 20 && l.commands[i].h == 10); break;
    }
    assert(i < l.count); sb_release(&l.arena);
    n[2].style.inset_mask = 8; n[2].style.inset[3] = INT_MAX;
    l = (sb_layout){0}; l.arena.view = v; l.width = 100; l.zoom = 300; v->error = NULL;
    assert(sb_build_layout(&l, &d) == -1 && *sb_view_error(v));
    sb_release(&l.arena); sb_view_destroy(v);
}
static void relative_position_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[5]; sb_document d = {0}; sb_layout l = {0}; size_t i; int before = 0, after = 0;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "div", "", 0, 2, 3, style(SB_BLOCK, 16));
    n[1].style.position = SB_RELATIVE; n[1].style.inset_mask = 15;
    n[1].style.inset[0] = -3; n[1].style.inset[1] = 20;
    n[1].style.inset[2] = 20; n[1].style.inset[3] = -5;
    init_node(&n[2], NULL, "a", 1, 0, 0, style(SB_INLINE, 16));
    init_node(&n[3], "div", "", 0, 4, 0, style(SB_BLOCK, 16));
    init_node(&n[4], NULL, "b", 3, 0, 0, style(SB_INLINE, 16));
    d.nodes = n; d.count = 5; l.arena.view = v; l.width = 100;
    assert(sb_build_layout(&l, &d) == 0 && l.height == 32);
    for (i = 0; i < l.count; ++i) {
        sb_command *c = &l.commands[i];
        if (c->op == SB_TEXT && c->node == 2) { assert(c->x == -5 && c->y == -3); ++before; }
        if (c->op == SB_TEXT && c->node == 4) { assert(c->x == 0 && c->y == 16); ++after; }
    }
    assert(before == 1 && after == 1 && l.layers);
    sb_release(&l.arena); sb_view_destroy(v);
}
static int word_y(sb_view *v, const char *word) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_TEXT && !strcmp(v->layout.commands[i].text, word))
            return v->layout.commands[i].y;
    assert(!"missing text command");
    return -1;
}
static void white_space_modes(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    const char *html = "<p style='white-space:nowrap;overflow-wrap:anywhere'>"
                       "aa  <span>bb<wbr>cc</span> dd<br>ee</p>";
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 20));
    assert(!strcmp(sb_view_text(v), "aa bbcc dd\nee"));
    assert(word_y(v, "aa") == 0 && word_y(v, "bb") == 0 &&
           word_y(v, "cc") == 0 && word_y(v, "dd") == 0 && word_y(v, "ee") == 16);
    assert(!sb_view_select(v, 0, 10));
    size_t len;
    const char *selected = sb_view_selection(v, &len);
    assert(selected && len == 10 && !memcmp(selected, "aa bbcc dd", 10));
    sb_view_destroy(v);

    html = "<p style='white-space:pre-line'>aa  <span>bb </span>\n \tcc<br>dd"
           "<span hidden>not shown</span></p>";
    v = sb_view_create(metrics, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 20));
    assert(!strcmp(sb_view_text(v), "aa bb\ncc\ndd"));
    assert(word_y(v, "aa") == 0 && word_y(v, "bb") == 16 &&
           word_y(v, "cc") == 32 && word_y(v, "dd") == 48);
    assert(!sb_view_select(v, 0, 11));
    selected = sb_view_selection(v, &len);
    assert(selected && len == 11 && !memcmp(selected, "aa bb\ncc\ndd", 11));
    sb_view_destroy(v);

    html = "<p style='white-space:nowrap'>aa <span style='white-space:normal'>"
           "bb cc</span></p>";
    v = sb_view_create(metrics, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 20));
    assert(!strcmp(sb_view_text(v), "aa bb cc"));
    assert(word_y(v, "aa") == 0 && word_y(v, "bb") == 0 && word_y(v, "cc") == 16);
    sb_view_destroy(v);

    html = "<p style='white-space:nowrap'>你好世界</p>";
    v = sb_view_create(unicode_metrics, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 10));
    assert(word_y(v, "你好世界") == 0);
    sb_view_destroy(v);
    html = "<p style='white-space:nowrap'><span style='white-space:normal'>"
           "<span style='white-space:nowrap'>aa </span> </span>bb</p>";
    v = sb_view_create(metrics, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 20));
    assert(!strcmp(sb_view_text(v), "aa bb"));
    assert(word_y(v, "aa") == 0 && word_y(v, "bb") == 16);
    sb_view_destroy(v);
    html = "<p>x <nobr>aa bb</nobr></p>";
    v = sb_view_create(metrics, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 25));
    assert(!strcmp(sb_view_text(v), "x aa bb"));
    assert(word_y(v, "x") == 0 && word_y(v, "aa") == 16 && word_y(v, "bb") == 16);
    sb_view_destroy(v);
    const char *joined[] = {"<p>x a<nobr>a bb</nobr></p>",
                            "<p>x <span>a</span><nobr>a bb</nobr></p>",
                            "<p>x a<nobr>a\tbb </nobr><span hidden>skip</span> cc</p>"};
    for (size_t i = 0; i < sizeof(joined) / sizeof(joined[0]); ++i) {
        v = sb_view_create(metrics, NULL, NULL);
        assert(v && !sb_view_load_html(v, joined[i], strlen(joined[i])) && !sb_view_layout(v, 25));
        assert(!strcmp(sb_view_text(v), i == 2 ? "x aa bb cc" : "x aa bb"));
        assert(word_y(v, "x") == 0 && word_y(v, "a") == 16 && word_y(v, "bb") == 16);
        if (i == 2) assert(word_y(v, "cc") == 32);
        sb_view_destroy(v);
    }
    html = "<p>x a<nobr>a bb </nobr><input type=checkbox> cc</p>";
    v = sb_view_create(metrics, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 25));
    assert(word_y(v, "x") == 0 && word_y(v, "a") == 16 && word_y(v, "bb") == 16);
    int control = 0;
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_CHECKBOX) {
            assert(v->layout.commands[i].x == 0 && v->layout.commands[i].y == 32);
            ++control;
        }
    assert(control == 1 && word_y(v, "cc") == 54);
    sb_view_destroy(v);
    html = "<p style='white-space:nowrap'>aa<input type=checkbox>bb</p>";
    v = sb_view_create(metrics, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 25));
    assert(word_y(v, "aa") == 6 && word_y(v, "bb") == 6);
    control = 0;
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_CHECKBOX) {
            assert(v->layout.commands[i].x == 10 && v->layout.commands[i].y == 0);
            ++control;
        }
    assert(control == 1);
    sb_view_destroy(v);
    html = "<p><input type=checkbox><nobr> aa</nobr></p>";
    v = sb_view_create(metrics, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 25));
    assert(word_y(v, "aa") == 22);
    control = 0;
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_CHECKBOX) {
            assert(v->layout.commands[i].x == 0 && v->layout.commands[i].y == 0);
            ++control;
        }
    assert(control == 1);
    sb_view_destroy(v);
    for (int nowrap = 0; nowrap < 2; ++nowrap) {
        html = nowrap ? "<p style='white-space:nowrap'>你<input type=checkbox>好</p>"
                      : "<p>你<input type=checkbox>好</p>";
        v = sb_view_create(unicode_metrics, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 20));
        assert(word_y(v, "你") == (nowrap ? 6 : 0));
        assert(word_y(v, "好") == (nowrap ? 6 : 38));
        sb_view_destroy(v);
    }
}
static void atomic_image_wrap(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[5]; sb_document d = {0}; uint32_t pixel = 0;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "p", "", 0, 2, 0, style(SB_BLOCK, 16));
    init_node(&n[2], NULL, "aa", 1, 0, 3, style(SB_INLINE, 16));
    init_node(&n[3], "img", "", 1, 0, 4, style(SB_INLINE, 16));
    n[3].pixels = &pixel; n[3].image_width = n[3].image_height = 18;
    init_node(&n[4], NULL, "bb", 1, 0, 0, style(SB_INLINE, 16));
    d.nodes = n; d.count = 5;
    for (int nowrap = 0; nowrap < 2; ++nowrap) {
        for (size_t i = 1; i < 5; ++i) n[i].style.nowrap = nowrap;
        sb_layout l = {0}; l.arena.view = v; l.width = 25;
        assert(!sb_build_layout(&l, &d));
        int image = 0, before = 0, after = 0;
        for (size_t i = 0; i < l.count; ++i) {
            sb_command *c = &l.commands[i];
            if (c->op == SB_IMAGE) {
                assert(c->x == (nowrap ? 10 : 0) && c->y == (nowrap ? 0 : 16)); ++image;
            } else if (c->op == SB_TEXT && c->node == 2) {
                assert(c->y == (nowrap ? 6 : 0)); ++before;
            } else if (c->op == SB_TEXT && c->node == 4) {
                assert(c->y == (nowrap ? 6 : 38)); ++after;
            }
        }
        assert(image == 1 && before == 1 && after == 1);
        sb_release(&l.arena);
    }
    sb_view_destroy(v);
}
static void wbr_checks(void) {
    const char *html = "<p><a href='#target'>abcd<wbr>efgh</a></p>";
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    for (int pass = 0; pass < 2; ++pass) {
        assert(!sb_view_layout(v, pass ? 100 : 25));
        assert(!strcmp(sb_view_text(v), "abcdefgh"));
        assert(!sb_view_select(v, 0, 8));
        size_t length;
        const char *selected = sb_view_selection(v, &length);
        assert(selected && length == 8 && !memcmp(selected, "abcdefgh", 8));
        const sb_command *first = NULL, *second = NULL;
        for (size_t i = 0; i < v->layout.count; ++i) {
            const sb_command *c = &v->layout.commands[i];
            if (c->op == SB_TEXT && !strcmp(c->text, "abcd")) first = c;
            if (c->op == SB_TEXT && !strcmp(c->text, "efgh")) second = c;
        }
        assert(first && second && first->x == 0 && first->y == 0);
        assert(second->x == (pass ? 20 : 0) && second->y == (pass ? 0 : 16));
        assert(first->link && first->link == second->link);
        assert(sb_view_link_at(v, first->x + 1, first->y + 1) == first->link);
        assert(sb_view_link_at(v, second->x + 1, second->y + 1) == first->link);
    }
    sb_view_destroy(v);
    const char *other[] = {"<p>abcd<wbr hidden>efgh</p>",
                           "<p style='white-space:pre'>abcd<wbr>efgh</p>"};
    for (size_t k = 0; k < sizeof(other) / sizeof(other[0]); ++k) {
        v = sb_view_create(metrics, NULL, NULL);
        assert(v && !sb_view_load_html(v, other[k], strlen(other[k])) && !sb_view_layout(v, 25));
        assert(!strcmp(sb_view_text(v), "abcdefgh"));
        assert(sb_view_text_y(v, 0) == sb_view_text_y(v, 4));
        sb_view_destroy(v);
    }
    {
        const char *input = "<p><a href='#x'><span>ab </span><wbr id=spot>"
                            "<span>cd</span></a></p>";
        v = sb_view_create(metrics, NULL, NULL);
        assert(v && !sb_view_load_html(v, input, strlen(input)) && !sb_view_layout(v, 40));
        assert(!strcmp(sb_view_text(v), "ab cd") && !sb_view_select(v, 0, 5));
        size_t len;
        const char *selection = sb_view_selection(v, &len);
        assert(selection && len == 5 && !memcmp(selection, "ab cd", 5));
        const sb_command *before = NULL, *after = NULL;
        for (size_t i = 0; i < v->layout.count; ++i) {
            const sb_command *c = &v->layout.commands[i];
            if (c->op == SB_TEXT && !strcmp(c->text, "ab")) before = c;
            if (c->op == SB_TEXT && !strcmp(c->text, "cd")) after = c;
        }
        assert(before && after && before->x == 0 && after->x == 15 && after->y == 0);
        assert(sb_view_fragment_y(v, "#spot") == 0);
        assert(sb_view_link_at(v, 1, 1) == sb_view_link_at(v, 16, 1));
        sb_view_destroy(v);
    }
}
static void overflow_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[2]; sb_document d = {0}; sb_layout l = {0};
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "div", "", 0, 0, 0, style(SB_BLOCK, 16));
    n[1].style.width = INT_MAX; n[1].style.margin[3] = 1;
    d.nodes = n; d.count = 2; l.arena.view = v; l.width = 50;
    assert(sb_build_layout(&l, &d) == -1 && *sb_view_error(v));
    sb_release(&l.arena); sb_view_destroy(v);
}
static void asymmetric_padding_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[3]; sb_document d = {0}; sb_layout l = {0};
    uint32_t pixel = 0;
    size_t i; int pass, fill = 0, clip = 0, text = 0;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "div", "", 0, 2, 0, style(SB_BLOCK, 16));
    init_node(&n[2], NULL, "x", 1, 0, 0, style(SB_INLINE, 16));
    n[1].style.padding[0] = 2; n[1].style.padding[1] = 5;
    n[1].style.padding[2] = 7; n[1].style.padding[3] = 11;
    n[1].style.border = 1; n[1].style.width = 60; n[1].style.height = 40;
    n[1].style.border_box = true; n[1].style.clip_overflow = true;
    n[1].style.has_background = true; n[1].style.background = 0xabc123;
    d.nodes = n; d.count = 3; l.arena.view = v; l.width = 100;
    assert(!sb_build_layout(&l, &d) && l.height == 40);
    for (i = 0; i < l.count; ++i) {
        sb_command *c = &l.commands[i];
        if (c->node == 1 && c->op == SB_FILL && c->color == 0xabc123) {
            assert(c->x == 0 && c->y == 0 && c->w == 60 && c->h == 40); ++fill;
        }
        if (c->node == 1 && c->op == SB_PUSH_CLIP) {
            assert(c->x == 1 && c->y == 1 && c->w == 58 && c->h == 38); ++clip;
        }
        if (c->node == 2 && c->op == SB_TEXT) {
            assert(c->x == 12 && c->y == 3); ++text;
        }
    }
    assert(fill == 1 && clip == 1 && text == 1);
    sb_release(&l.arena);
    /* Both inline and block replaced elements use the corresponding axis. */
    n[1].tag = "img"; n[1].first = 0; n[1].pixels = &pixel;
    n[1].image_width = 40; n[1].image_height = 20;
    for (pass = 0; pass < 2; ++pass) {
        int found = 0;
        n[1].style.display = pass ? SB_BLOCK : SB_INLINE;
        l = (sb_layout){0}; l.arena.view = v; l.width = 100;
        assert(!sb_build_layout(&l, &d));
        for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_IMAGE) {
            assert(l.commands[i].x == 12 && l.commands[i].y == 3 &&
                   l.commands[i].w == 42 && l.commands[i].h == 29);
            ++found;
        }
        assert(found == 1); sb_release(&l.arena);
    }
    n[1].style.padding[2] = -1001;
    l = (sb_layout){0}; l.arena.view = v; l.width = 100;
    assert(sb_build_layout(&l, &d) == -1);
    sb_release(&l.arena); sb_view_destroy(v);
}
static void percentage_padding_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[3]; sb_document d = {0}; sb_layout l = {0};
    size_t i; int found = 0;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "div", "", 0, 2, 0, style(SB_BLOCK, 16));
    init_node(&n[2], NULL, "x", 1, 0, 0, style(SB_INLINE, 16));
    n[1].style.padding[0] = -10; n[1].style.padding[1] = INT_MIN;
    n[1].style.padding[2] = -20; n[1].style.padding[3] = -5;
    d.nodes = n; d.count = 3; l.arena.view = v; l.width = 100; l.zoom = 150;
    assert(!sb_build_layout(&l, &d));
    for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_TEXT && l.commands[i].node == 2) {
        assert(l.commands[i].x == 5 && l.commands[i].y == 10); ++found;
    }
    assert(found == 1); sb_release(&l.arena);
    /* A nested percentage resolves against its parent's content width. */
    n[1].style.width = 50; n[1].style.padding[0] = n[1].style.padding[2] = 0;
    n[1].style.padding[3] = 0;
    n[2].tag = "div"; n[2].text = ""; n[2].style = style(SB_BLOCK, 16);
    n[2].style.padding[0] = -10; n[2].style.has_background = true;
    n[2].style.background = 0xabcdef;
    l = (sb_layout){0}; l.arena.view = v; l.width = 100;
    assert(!sb_build_layout(&l, &d)); found = 0;
    for (i = 0; i < l.count; ++i) if (l.commands[i].node == 2 &&
        l.commands[i].op == SB_FILL && l.commands[i].color == 0xabcdef) {
        assert(l.commands[i].h == 5); ++found;
    }
    assert(found == 1); sb_release(&l.arena); sb_view_destroy(v);
}
static void percentage_image_position_checks(void) {
    sb_view *v = sb_view_create(metrics, NULL, NULL);
    sb_node n[4]; sb_document d = {0}; sb_layout l = {0};
    uint32_t pixel = 0; size_t i; int pass, found;
    assert(v);
    init_node(&n[0], "html", "", 0, 1, 0, style(SB_BLOCK, 16));
    init_node(&n[1], "img", "", 0, 0, 0, style(SB_INLINE, 16));
    n[1].pixels = &pixel; n[1].image_width = n[1].image_height = 10;
    n[1].style.width = n[1].style.height = 40; n[1].style.border_box = true;
    for (i = 0; i < 4; ++i) n[1].style.padding[i] = -10;
    d.nodes = n; d.count = 2;
    for (pass = 0; pass < 2; ++pass) {
        n[1].style.display = pass ? SB_BLOCK : SB_INLINE;
        l = (sb_layout){0}; l.arena.view = v; l.width = 100; found = 0;
        assert(!sb_build_layout(&l, &d));
        for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_IMAGE) {
            assert(l.commands[i].x == 10 && l.commands[i].y == 10 &&
                   l.commands[i].w == 20 && l.commands[i].h == 20); ++found;
        }
        assert(found == 1); sb_release(&l.arena);
    }
    /* The absolute child resolves padding against the padding box (100px),
     * while the parent's own padding resolves against its containing width. */
    init_node(&n[1], "div", "", 0, 2, 0, style(SB_BLOCK, 16));
    n[1].style.position = SB_RELATIVE; n[1].style.width = 80;
    n[1].style.padding[1] = n[1].style.padding[3] = -10;
    init_node(&n[2], "div", "", 1, 3, 0, style(SB_BLOCK, 16));
    n[2].style.position = SB_ABSOLUTE; n[2].style.inset_mask = 9;
    n[2].style.inset[0] = 5; n[2].style.inset[3] = 7;
    n[2].style.width = 40; n[2].style.border_box = true;
    for (i = 0; i < 4; ++i) n[2].style.padding[i] = -10;
    init_node(&n[3], NULL, "x", 2, 0, 0, style(SB_INLINE, 16));
    d.count = 4; l = (sb_layout){0}; l.arena.view = v; l.width = 100; found = 0;
    assert(!sb_build_layout(&l, &d));
    for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_TEXT && l.commands[i].node == 3) {
        assert(l.commands[i].x == 17 && l.commands[i].y == 15); ++found;
    }
    assert(found == 1); sb_release(&l.arena);
    n[2].style.position = SB_RELATIVE; n[2].style.inset[0] = 3; n[2].style.inset[3] = 4;
    l = (sb_layout){0}; l.arena.view = v; l.width = 100; found = 0;
    assert(!sb_build_layout(&l, &d));
    for (i = 0; i < l.count; ++i) if (l.commands[i].op == SB_TEXT && l.commands[i].node == 3) {
        assert(l.commands[i].x == 22 && l.commands[i].y == 11); ++found;
    }
    assert(found == 1); sb_release(&l.arena); sb_view_destroy(v);
}
int main(void) {
    atomic_image_wrap();
    white_space_modes();
    wbr_checks();
    percentage_image_position_checks();
    percentage_padding_checks();
    asymmetric_padding_checks();
    layout_checks();
    extended_checks();
    list_wrapping_checks();
    multi_digit_list_checks();
    logical_text_checks();
    logical_image_checks();
    image_space_checks();
    pre_boundary_checks();
    pre_wrap_boundary_checks();
    zoom_checks();
    unicode_break_checks();
    responsive_image_checks();
    inline_image_box_checks();
    block_clip_checks();
    positioned_overlay_checks();
    positioned_insets_checks();
    relative_position_checks();
    overflow_checks();
    puts("layout checks passed");
    return 0;
}
