#include "core/internal.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>

static void node(sb_node *n, const char *tag, size_t parent) {
    memset(n, 0, sizeof(*n));
    n->tag = tag;
    n->text = "";
    n->id = "";
    n->classes = "";
    n->inline_css = "";
    n->parent = parent;
}
static void overflow_wrap(sb_view *view) {
    sb_node nodes[7];
    sb_document doc = {0};
    doc.arena.view = view;
    doc.nodes = nodes;
    doc.count = 7;
    node(&nodes[0], "html", 0);
    node(&nodes[1], "body", 0);
    node(&nodes[2], "p", 1);
    node(&nodes[3], "span", 2);
    node(&nodes[4], NULL, 3);
    node(&nodes[5], "style", 0);
    node(&nodes[6], NULL, 5);
    nodes[5].first = 6;
    assert(!sb_style_document(&doc));
    assert(!nodes[0].style.overflow_wrap && !nodes[4].style.overflow_wrap);

    nodes[6].text = "body {overflow-wrap:anywhere} p {word-wrap:normal}"
                    "p {overflow-wrap:inherit} span {word-wrap:break-word}"
                    "@media (max-width:600px) {body {word-wrap:normal}}";
    assert(!sb_style_for_viewport(&doc, 800, 100));
    assert(nodes[1].style.overflow_wrap && nodes[2].style.overflow_wrap &&
           nodes[3].style.overflow_wrap && nodes[4].style.overflow_wrap);
    assert(!sb_style_for_viewport(&doc, 600, 100));
    assert(!nodes[1].style.overflow_wrap && !nodes[2].style.overflow_wrap &&
           nodes[3].style.overflow_wrap && nodes[4].style.overflow_wrap);

    nodes[2].inline_css = "word-wrap:break-word; overflow-wrap:normal";
    nodes[3].inline_css = "overflow-wrap:anywhere; word-wrap:inherit";
    assert(!sb_style_for_viewport(&doc, 800, 100));
    assert(!nodes[2].style.overflow_wrap && !nodes[3].style.overflow_wrap &&
           !nodes[4].style.overflow_wrap);
    nodes[2].inline_css = "overflow-wrap:normal; word-wrap:AnYwHeRe";
    nodes[3].inline_css = "word-wrap:normal !important; overflow-wrap:break-word;"
                          "overflow-wrap:anywhere extra !important; word-wrap:initial !important";
    assert(!sb_style_for_viewport(&doc, 800, 100));
    assert(nodes[2].style.overflow_wrap && !nodes[3].style.overflow_wrap);
    nodes[3].inline_css = "overflow-wrap:normal; word-wrap:inherit !important;"
                          "overflow-wrap:normal";
    assert(!sb_style_for_viewport(&doc, 800, 100));
    assert(nodes[3].style.overflow_wrap && nodes[4].style.overflow_wrap);
    nodes[1].inline_css = "overflow-wrap:normal !important";
    nodes[2].inline_css = "word-wrap:inherit";
    assert(!sb_style_for_viewport(&doc, 800, 100));
    assert(!nodes[1].style.overflow_wrap && !nodes[2].style.overflow_wrap &&
           !nodes[3].style.overflow_wrap && !nodes[4].style.overflow_wrap);
}
static void line_heights(sb_view *view) {
    sb_node nodes[10];
    sb_document doc = {0};
    doc.arena.view = view;
    doc.nodes = nodes;
    doc.count = 10;
    node(&nodes[0], "html", 0);
    node(&nodes[1], "body", 0);
    node(&nodes[2], "p", 1);
    node(&nodes[3], "span", 2);
    node(&nodes[4], NULL, 3);
    node(&nodes[5], "p", 1);
    node(&nodes[6], "p", 1);
    node(&nodes[7], "style", 0);
    node(&nodes[8], NULL, 7);
    node(&nodes[9], "span", 5);
    nodes[7].first = 8;
    nodes[0].inline_css = "line-height:1rem; font-size:24px";
    nodes[1].inline_css = "font-size:20px; line-height:1.5";
    nodes[2].inline_css = "font-size:10px";
    nodes[5].inline_css = "line-height:150%; font-size:20px";
    nodes[6].inline_css = "font-size:20px; line-height:1.5em";
    nodes[9].inline_css = "font-size:10px";
    assert(!sb_style_document(&doc));
    assert(nodes[0].style.line_kind == SB_LINE_LENGTH && nodes[0].style.line_height == 24000);
    assert(nodes[1].style.line_kind == SB_LINE_NUMBER && nodes[1].style.line_height == 1500);
    assert(nodes[2].style.font_size == 10 && nodes[2].style.line_kind == SB_LINE_NUMBER &&
           nodes[2].style.line_height == 1500);
    assert(nodes[3].style.line_kind == SB_LINE_NUMBER && nodes[4].style.line_height == 1500);
    assert(nodes[5].style.line_kind == SB_LINE_LENGTH && nodes[5].style.line_height == 30000);
    assert(nodes[6].style.line_kind == SB_LINE_LENGTH && nodes[6].style.line_height == 30000);
    assert(nodes[9].style.font_size == 10 && nodes[9].style.line_height == 30000);
    nodes[5].inline_css = "font-size:20px; line-height:150%";
    nodes[6].inline_css = "line-height:1.5em; font-size:20px";
    assert(!sb_style_document(&doc));
    assert(nodes[5].style.line_height == 30000 && nodes[6].style.line_height == 30000);
    nodes[2].inline_css = "line-height:normal; font-size:10px";
    nodes[3].inline_css = "line-height:inherit";
    nodes[5].inline_css = "line-height:12.345px";
    nodes[6].inline_css = "line-height:.5";
    assert(!sb_style_document(&doc));
    assert(nodes[2].style.line_kind == SB_LINE_NORMAL && nodes[2].style.line_height == 0 &&
           nodes[3].style.line_kind == SB_LINE_NORMAL &&
           nodes[4].style.line_kind == SB_LINE_NORMAL);
    assert(nodes[5].style.line_kind == SB_LINE_LENGTH && nodes[5].style.line_height == 12345 &&
           nodes[9].style.line_height == 12345);
    assert(nodes[6].style.line_kind == SB_LINE_NUMBER && nodes[6].style.line_height == 500);
    nodes[2].inline_css = "line-height:0";
    nodes[3].inline_css = "line-height:0px";
    nodes[5].inline_css = "line-height:0%; font-size:20px";
    nodes[6].inline_css = "line-height:0em";
    assert(!sb_style_document(&doc));
    assert(nodes[2].style.line_kind == SB_LINE_NUMBER && nodes[2].style.line_height == 0);
    assert(nodes[3].style.line_kind == SB_LINE_LENGTH && nodes[3].style.line_height == 0 &&
           nodes[4].style.line_kind == SB_LINE_LENGTH && nodes[4].style.line_height == 0);
    assert(nodes[5].style.line_kind == SB_LINE_LENGTH && nodes[5].style.line_height == 0 &&
           nodes[6].style.line_kind == SB_LINE_LENGTH && nodes[6].style.line_height == 0);
    nodes[2].inline_css = "line-height:100";
    nodes[3].inline_css = "line-height:100em";
    nodes[5].inline_css = "line-height:16384px";
    nodes[6].inline_css = "font-size:20px; line-height:10000%";
    assert(!sb_style_document(&doc));
    assert(nodes[2].style.line_kind == SB_LINE_NUMBER && nodes[2].style.line_height == 100000);
    assert(nodes[3].style.line_kind == SB_LINE_LENGTH && nodes[3].style.line_height == 2000000);
    assert(nodes[5].style.line_kind == SB_LINE_LENGTH && nodes[5].style.line_height == 16384000);
    assert(nodes[6].style.line_kind == SB_LINE_LENGTH && nodes[6].style.line_height == 2000000);
    nodes[2].inline_css = "line-height:1.234; line-height:-1; line-height:100.001;"
                          "line-height:16384.001px; line-height:100.001em;"
                          "line-height:100.001rem; line-height:10000.001%;"
                          "line-height:1.2345; line-height:1.; line-height:auto;";
    nodes[3].inline_css = "line-height:inherit";
    assert(!sb_style_document(&doc));
    assert(nodes[2].style.line_kind == SB_LINE_NUMBER && nodes[2].style.line_height == 1234 &&
           nodes[3].style.line_kind == SB_LINE_NUMBER && nodes[3].style.line_height == 1234);
    nodes[8].text = "p {line-height:1.25 !important} @media (max-width:400px) "
                    "{p {line-height:2 !important}}";
    nodes[2].inline_css = "line-height:3; font-size:12px";
    nodes[5].inline_css = "line-height:4 !important";
    nodes[6].inline_css = "line-height:inherit !important";
    assert(!sb_style_for_viewport(&doc, 600, 100));
    assert(nodes[2].style.line_height == 1250 && nodes[5].style.line_height == 4000 &&
           nodes[6].style.line_height == 1500);
    assert(!sb_style_for_viewport(&doc, 300, 100));
    assert(nodes[2].style.line_height == 2000 && nodes[5].style.line_height == 4000 &&
           nodes[6].style.line_height == 1500);
    sb_release(&doc.arena);
}

static void structural_selectors(sb_view *view) {
    sb_node n[11];
    sb_document doc = {.nodes = n, .count = 11};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "body", 0); node(&n[2], "style", 0);
    node(&n[3], NULL, 2); node(&n[4], NULL, 1); node(&n[5], "div", 1);
    node(&n[6], NULL, 1); node(&n[7], "div", 1); node(&n[8], "div", 1);
    node(&n[9], NULL, 5); node(&n[10], "span", 7);
    n[0].first = 1; n[1].next = 2; n[2].first = 3;
    n[1].first = 4; n[4].next = 5; n[5].next = 6; n[6].next = 7; n[7].next = 8;
    n[4].text = " "; n[6].text = "text"; n[5].first = 9; n[9].text = " ";
    n[7].first = 10; n[5].classes = "x"; n[8].classes = "x";
    n[3].text = ":root:first-child:last-child:only-child{color:#123456}"
                "body > div:first-child{color:red} .x{color:blue}"
                "div:last-child:empty{background:green}"
                "body div:only-child{background:red} div > span:only-child{background:blue}"
                "div:LAST-CHILD, div > span:only-child{padding:2px}"
                "body > div:nth-child(2n){width:10px}"
                "body > div:nth-last-child(1){height:11px}"
                "body > div:nth-of-type(odd){margin:3px}"
                "body > div:nth-last-of-type(2){border:3px solid red}"
                "span:only-of-type:first-of-type:last-of-type{width:7px}"
                ":root:first-of-type:last-of-type:only-of-type:nth-child(1){height:4px}"
                "div:nth-child(2n+){padding:9px}"
                "div:first-child:empty{background:red}"
                "div:first-child,div:bogus{padding:8px}"
                "div:nth-unknown(2){border:2px solid red}";
    assert(!sb_style_document(&doc));
    assert(n[0].style.color == 0x123456 && n[0].style.height == 4);
    assert(n[5].style.color == 0xff0000 && !n[5].style.has_background && n[5].style.padding[0] == 0 &&
           n[5].style.margin[0] == 3 && n[5].style.width == 0);
    assert(!n[7].style.has_background && n[7].style.border == 3 && n[7].style.width == 10 &&
           n[7].style.margin[0] == 0);
    assert(n[8].style.color == 0x0000ff && n[8].style.background == 0x008000 &&
           n[8].style.padding[0] == 2 && n[8].style.height == 11 && n[8].style.margin[0] == 3);
    assert(n[10].style.has_background && n[10].style.background == 0x0000ff &&
           n[10].style.padding[0] == 2 && n[10].style.width == 7);
    node(&n[10], "plaintext", 7);
    assert(!sb_style_document(&doc) && n[10].style.pre && n[10].style.display == SB_BLOCK);
    sb_release(&doc.arena);
}
static void sibling_selectors(sb_view *view) {
    sb_node n[11];
    sb_document doc = {.nodes = n, .count = 11};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "body", 0); node(&n[2], "style", 0);
    node(&n[3], NULL, 2); node(&n[4], "div", 1); node(&n[5], NULL, 1);
    node(&n[6], "div", 1); node(&n[7], NULL, 1); node(&n[8], "div", 1);
    node(&n[9], "span", 1); node(&n[10], "span", 8);
    n[0].first = 1; n[1].next = 2; n[2].first = 3;
    n[1].first = 4; n[4].next = 5; n[5].next = 6; n[6].next = 7;
    n[7].next = 8; n[8].next = 9; n[8].first = 10;
    n[4].classes = "a"; n[6].classes = n[8].classes = "b";
    n[6].inline_css = "display:none"; /* Hidden elements still participate. */
    n[5].text = "whitespace and text"; n[7].text = " ";
    n[3].text = "body > .a + .b{width:11px}"
                "body > .a ~ .b{height:12px}"
                ".a + .b + .b{padding:3px}"
                "body .a ~ .b + span{background:blue}"
                ".a ~ .b ~ span{margin-left:7px}"
                "body > .a ~ .b > span{background:green}"
                ".a + span{border:2px solid red}"
                ".a ~ .b + span, .a + ~ span{background:red !important}"
                ".a + {color:red !important} .a ~~ .b{color:red !important}";
    assert(!sb_style_document(&doc));
    assert(n[6].style.width == 11 && n[6].style.height == 12);
    assert(!n[8].style.width && n[8].style.height == 12 && n[8].style.padding[0] == 3);
    assert(n[9].style.has_background && n[9].style.background == 0x0000ff &&
           !n[9].style.border && n[9].style.margin[3] == 7);
    assert(n[10].style.has_background && n[10].style.background == 0x008000);

    /* Child indices need not follow sibling order: 8, text, 6, text, 4, 9. */
    n[1].first = 8; n[8].next = 5; n[5].next = 6; n[6].next = 7;
    n[7].next = 4; n[4].next = 9; n[9].next = 0;
    n[3].text = ".a + span{border:2px solid red} .b ~ span{width:17px}"
                ".a ~ .b{height:12px} .b + .b{padding:3px}";
    assert(!sb_style_document(&doc));
    assert(n[9].style.border == 2 && n[9].style.width == 17);
    assert(n[6].style.padding[0] == 3 && !n[6].style.height && !n[8].style.height);
    sb_release(&doc.arena);
}
/* Compound 32 uses the high bit of the matcher; 33 exceeds the limit. */
static void sibling_selector_limit(sb_view *view) {
    sb_node n[35];
    sb_document doc = {.nodes = n, .count = 35};
    char sheet[256];
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "style", 0); node(&n[2], NULL, 1);
    n[1].first = 2; n[0].first = 3;
    for (int i = 3; i < 35; ++i) {
        node(&n[i], "div", 0);
        if (i < 34) n[i].next = (size_t)i + 1;
    }
    size_t used = 0;
    for (int i = 0; i < 32; ++i) {
        if (i) sheet[used++] = '+';
        sheet[used++] = '*';
    }
    strcpy(sheet + used, "{background:red}");
    n[2].text = sheet;
    assert(!sb_style_document(&doc));
    assert(!n[33].style.has_background && n[34].style.has_background &&
           n[34].style.background == 0xff0000);
    strcpy(sheet + used, "+*{background:red}");
    assert(sb_style_document(&doc) == -1);
    sb_release(&doc.arena);
}
static void attribute_selectors(sb_view *view) {
    sb_node n[6];
    sb_document doc = {.nodes = n, .count = 6};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "body", 0); node(&n[2], "style", 0);
    node(&n[3], NULL, 2); node(&n[4], "div", 1); node(&n[5], "div", 1);
    n[0].first = 1; n[1].next = 2; n[2].first = 3;
    n[1].first = 4; n[4].next = 5;
    sb_attr type = {.name = "type", .value = "A"};
    sb_attr duplicate = {.name = "data", .value = "wrong", .next = &type};
    sb_attr data = {.name = "data", .value = "Hello-world token", .next = &duplicate};
    n[4].attributes = n[5].attributes = &data;
    n[5].xml_attributes = true;
    static const struct { const char *selector; bool html, xml; } cases[] = {
        {"[DATA]", true, false}, {"[data]", true, true},
        {"[data='Hello-world token']", true, true}, {"[data=wrong]", false, false},
        {"[data~=token]", true, true}, {"[data~='world token']", false, false},
        {"[data|=Hello]", true, true}, {"[data^=Hello]", true, true},
        {"[data$=token]", true, true}, {"[data*=world]", true, true},
        {"[data*=WORLD i]", true, true}, {"[data*=WORLD s]", false, false},
        {"[data^='']", false, false}, {"[data$='']", false, false},
        {"[data*='']", false, false}, {"[data~='']", false, false},
        {"[type=a]", true, false}, {"[type=a i]", true, true},
        {"[type=a s]", false, false}, {"[TYPE=A]", true, false},
        {"[missing]", false, false}, {"[data!='x']", false, false},
        {"[-]", false, false}, {"[-=bad]", false, false},
        {"[data=-]", false, false}, {"[data=--]", false, false},
        {"[data=Hello q]", false, false}, {"[data=Hello is]", false, false}
    };
    char css[256];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        int length = snprintf(css, sizeof css, "div%s{width:17px}", cases[i].selector);
        assert(length > 0 && (size_t)length < sizeof css);
        n[3].text = css;
        assert(!sb_style_document(&doc));
        assert((n[4].style.width == 17) == cases[i].html);
        assert((n[5].style.width == 17) == cases[i].xml);
    }
    n[3].text = "[data]{color:blue}div{color:red}"
                "body > [data] + div[data]{margin-left:2px}"
                "body > [data] ~ [data]{padding:4px}";
    assert(!sb_style_document(&doc));
    assert(n[4].style.color == 0x0000ff && n[5].style.color == 0x0000ff &&
           n[5].style.margin[3] == 2 && n[5].style.padding[0] == 4);
    data.value = "\xc3\x84Z";
    n[3].text = "[data='\xc3\x84z' i]{width:8px}[data='\xc3\xa4z' i]{height:9px}";
    assert(!sb_style_document(&doc) && n[4].style.width == 8 && !n[4].style.height);
    /* Commas and brackets inside quoted values remain in one selector. */
    data.value = "x,]y";
    n[3].text = "div[data='x,]y'],span{color:blue}"
                "div[data='x,]y']{background:green}"
                "div[data=bad i i]{width:9px} div[data=bad{height:4px}"
                "div[data='x,]y']{height:7px}";
    assert(!sb_style_document(&doc));
    assert(n[4].style.color == 0x0000ff && n[4].style.background == 0x008000 &&
           n[4].style.height == 7 && !n[4].style.width);
    /* className mutation supplies both presence and current value. */
    n[4].mutation_classes = true; n[4].classes = "";
    n[3].text = "[class]{width:6px}[class='']{height:8px}[class~=fresh]{padding:3px}";
    assert(!sb_style_document(&doc));
    assert(n[4].style.width == 6 && n[4].style.height == 8 && !n[4].style.padding[0]);
    n[4].classes = "fresh";
    assert(!sb_style_document(&doc) && n[4].style.width == 6 && !n[4].style.height &&
           n[4].style.padding[0] == 3 && !n[5].style.width);
    sb_release(&doc.arena);
}
static void whitespace_modes(sb_view *view) {
    sb_node n[10];
    sb_document doc = {.nodes = n, .count = 10};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "pre", 1);
    node(&n[3], "textarea", 1); node(&n[4], "plaintext", 1); node(&n[5], "nobr", 1);
    node(&n[6], "span", 2); node(&n[7], "span", 1); node(&n[8], "style", 0);
    node(&n[9], NULL, 8); n[8].first = 9;
    n[1].inline_css = "white-space:nowrap";
    assert(!sb_style_document(&doc));
    assert(n[1].style.nowrap && !n[1].style.pre && !n[1].style.pre_line);
    for (int i = 2; i <= 4; ++i)
        assert(n[i].style.pre && !n[i].style.nowrap && !n[i].style.pre_line);
    assert(n[5].style.nowrap && !n[5].style.pre && !n[5].style.pre_line);
    assert(n[6].style.pre && n[7].style.nowrap);
    n[2].inline_css = "white-space:inherit";
    n[3].inline_css = "white-space:unset";
    n[4].inline_css = "white-space:initial";
    n[5].inline_css = "white-space:pre-line";
    n[7].inline_css = "white-space:pre-line; white-space:invalid";
    assert(!sb_style_document(&doc));
    assert(n[2].style.nowrap && !n[2].style.pre && n[3].style.nowrap && !n[3].style.pre);
    assert(!n[4].style.pre && !n[4].style.nowrap && !n[4].style.pre_line);
    assert(n[5].style.pre_line && !n[5].style.pre && !n[5].style.nowrap);
    assert(n[6].style.nowrap && n[7].style.pre_line && !n[7].style.nowrap);
    n[9].text = "div {white-space:pre-line !important} span {white-space:pre !important}";
    n[1].inline_css = "white-space:nowrap";
    n[2].inline_css = "white-space:inherit";
    n[7].inline_css = "white-space:normal";
    assert(!sb_style_document(&doc));
    assert(n[1].style.pre_line && !n[1].style.nowrap && n[2].style.pre_line && !n[2].style.pre);
    assert(n[7].style.pre && !n[7].style.pre_line && !n[7].style.nowrap);
    sb_release(&doc.arena);
}
static void decoration_modes(sb_view *view) {
    sb_node n[15];
    sb_document doc = {.nodes = n, .count = 15};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "a", 0); node(&n[2], "span", 1);
    node(&n[3], "span", 2); node(&n[4], NULL, 3); node(&n[5], "span", 3);
    node(&n[6], "a", 0); node(&n[7], "a", 0); node(&n[8], "u", 0);
    node(&n[9], "ins", 0); node(&n[10], "s", 0); node(&n[11], "strike", 0);
    node(&n[12], "del", 0); node(&n[13], "style", 0); node(&n[14], NULL, 13);
    n[13].first = 14; n[1].href = "#"; n[6].href = "";
    n[1].inline_css = "color:red; text-decoration-color:green";
    n[2].inline_css = "color:blue; text-decoration:none";
    n[3].inline_css = "text-decoration:solid overline currentColor";
    n[5].inline_css = "position:absolute; text-decoration:line-through orange";
    n[6].inline_css = "text-decoration:none";
    assert(!sb_style_document(&doc));
    assert(n[1].style.decoration_line == SB_UNDERLINE && n[1].style.decoration_colors[0] == 0x008000);
    assert(!n[2].style.decoration_line && n[2].style.decorations == SB_UNDERLINE &&
           n[2].style.decoration_colors[0] == 0x008000);
    assert(n[3].style.decoration_line == SB_OVERLINE &&
           n[3].style.decorations == (SB_UNDERLINE | SB_OVERLINE) &&
           n[3].style.decoration_colors[0] == 0x008000 && n[3].style.decoration_colors[1] == 0x0000ff);
    assert(n[4].style.decorations == n[3].style.decorations && n[4].style.decoration_colors[1] == 0x0000ff);
    assert(n[5].style.decorations == SB_LINE_THROUGH && n[5].style.decoration_colors[2] == 0xffa500);
    assert(!n[6].style.decorations && !n[7].style.decorations);
    assert(n[8].style.decorations == SB_UNDERLINE && n[9].style.decorations == SB_UNDERLINE);
    for (int i = 10; i <= 12; ++i) assert(n[i].style.decorations == SB_LINE_THROUGH);
    n[3].inline_css = "text-decoration-color:red; text-decoration:underline overline; color:blue;"
                      "text-decoration:underline none red; text-decoration-line:underline underline";
    assert(!sb_style_document(&doc));
    assert(n[3].style.decoration_line == (SB_UNDERLINE | SB_OVERLINE) &&
           n[3].style.decoration_color == 0x0000ff && n[3].style.decoration_colors[0] == 0x0000ff &&
           n[3].style.decoration_colors[1] == 0x0000ff);
    n[3].inline_css = "text-decoration:underline red; text-decoration-color:green !important;"
                      "text-decoration:line-through blue; text-decoration-color:rgba(1,2,3,.5)";
    assert(!sb_style_document(&doc));
    assert(n[3].style.decoration_line == SB_LINE_THROUGH && n[3].style.decoration_color == 0x008000 &&
           n[3].style.decoration_colors[0] == 0x008000 && n[3].style.decoration_colors[2] == 0x008000);
    n[3].inline_css = "text-decoration-line:underline overline line-through !important;"
                      "text-decoration:none blue; text-decoration-color:currentColor; color:red";
    assert(!sb_style_document(&doc));
    assert(n[3].style.decoration_line == (SB_UNDERLINE | SB_OVERLINE | SB_LINE_THROUGH) &&
           n[3].style.decoration_color == 0xff0000 && n[3].style.decoration_colors[2] == 0xff0000);
    n[3].inline_css = "text-decoration:green underline auto; text-decoration:red overline auto auto";
    assert(!sb_style_document(&doc) && n[3].style.decoration_line == SB_UNDERLINE &&
           n[3].style.decoration_color == 0x008000);
    n[3].inline_css = "text-decoration:underline red; text-decoration:overline blue underline;"
                      "text-decoration:overline solid underline; text-decoration:overline auto underline";
    assert(!sb_style_document(&doc) && n[3].style.decoration_line == SB_UNDERLINE &&
           n[3].style.decoration_color == 0xff0000);
    n[3].inline_css = "text-decoration:blue solid auto blink underline overline;"
                      "text-decoration:blink blink red; text-decoration-line:blink blink;"
                      "text-decoration-line:none blink";
    assert(!sb_style_document(&doc) && n[3].style.decoration_line == (SB_UNDERLINE | SB_OVERLINE) &&
           n[3].style.decoration_color == 0x0000ff);
    n[3].inline_css = "text-decoration-line:underline blink; text-decoration-line:blink none";
    assert(!sb_style_document(&doc) && n[3].style.decoration_line == SB_UNDERLINE);
    n[3].inline_css = "text-decoration-line:blink";
    assert(!sb_style_document(&doc) && !n[3].style.decoration_line &&
           n[3].style.decorations == SB_UNDERLINE);
    sb_release(&doc.arena);
}
static void paragraph_alignment(sb_view *view) {
    sb_node n[8];
    sb_document doc = {.nodes = n, .count = 8};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "p", 1);
    node(&n[3], "span", 2); node(&n[4], "center", 1); node(&n[5], "p", 1);
    node(&n[6], "style", 0); node(&n[7], NULL, 6); n[6].first = 7;
    n[0].inline_css = "font-size:20px";
    n[1].inline_css = "text-indent:1.5em; text-align-last:right; font-size:12px";
    n[2].inline_css = "font-size:40px; text-indent:inherit; text-align-last:unset";
    n[4].hint_align = SB_ALIGN_RIGHT + 1;
    assert(!sb_style_document(&doc));
    assert(n[1].style.text_indent == 18 && !n[1].style.text_indent_percent &&
           n[2].style.text_indent == 18 && n[3].style.text_indent == 18);
    assert(n[1].style.text_align_last == SB_ALIGN_RIGHT && n[2].style.text_align_last == SB_ALIGN_RIGHT &&
           n[3].style.text_align_last == SB_ALIGN_RIGHT);
    assert(n[4].style.display == SB_BLOCK && n[4].style.text_align == SB_ALIGN_RIGHT &&
           n[4].style.text_align_last == SB_ALIGN_AUTO);
    n[4].inline_css = "text-align-last:left";
    assert(!sb_style_document(&doc) && n[4].style.text_align_last == SB_ALIGN_LEFT);
    n[4].hint_align = 0;
    n[4].inline_css = "";
    assert(!sb_style_document(&doc) && n[4].style.text_align == SB_ALIGN_CENTER &&
           n[4].style.text_align_last == SB_ALIGN_AUTO);
    n[4].inline_css = "text-align:unset";
    n[1].inline_css = "text-indent:-25%; text-align:center; text-align-last:end";
    n[2].inline_css = "text-indent:unset; text-align-last:initial";
    n[5].inline_css = "text-indent:0%; text-align-last:start";
    assert(!sb_style_document(&doc));
    assert(n[1].style.text_indent == -25 && n[1].style.text_indent_percent &&
           n[2].style.text_indent == -25 && n[2].style.text_indent_percent);
    assert(!n[5].style.text_indent && n[5].style.text_indent_percent);
    assert(n[1].style.text_align_last == SB_ALIGN_RIGHT && n[2].style.text_align_last == SB_ALIGN_AUTO &&
           n[5].style.text_align_last == SB_ALIGN_LEFT && n[4].style.text_align == SB_ALIGN_CENTER);
    n[1].inline_css = "text-indent:-1.25rem; text-indent:bogus; text-align-last:right; text-align:center";
    n[2].inline_css = "text-indent:initial; text-align-last:center !important; text-align:left";
    assert(!sb_style_document(&doc));
    assert(n[1].style.text_indent == -25 && !n[1].style.text_indent_percent &&
           n[1].style.text_align == SB_ALIGN_CENTER && n[1].style.text_align_last == SB_ALIGN_AUTO);
    assert(!n[2].style.text_indent && !n[2].style.text_indent_percent &&
           n[2].style.text_align_last == SB_ALIGN_CENTER);
    n[5].hint_align = SB_ALIGN_RIGHT + 1;
    n[5].inline_css = "text-align:initial; text-indent:4px; text-indent:2.5px;"
                      "text-indent:2..5px; text-indent:3ch";
    assert(!sb_style_document(&doc));
    assert(n[5].style.text_align == SB_ALIGN_LEFT && n[5].style.text_indent == 3 &&
           !n[5].style.text_indent_percent);
    n[5].inline_css = "text-indent:+1em; text-indent:-+1em; text-indent:++2rem;"
                      "text-indent:--2px; text-indent:+-3%; text-indent:++0";
    assert(!sb_style_document(&doc) && n[5].style.text_indent == 20 &&
           !n[5].style.text_indent_percent);
    n[5].parent = 4;
    n[5].hint_align = 0;
    n[4].hint_align = SB_ALIGN_RIGHT + 1;
    n[4].inline_css = "";
    n[5].inline_css = "text-indent:-1234%";
    assert(!sb_style_document(&doc) && n[4].style.text_align == SB_ALIGN_RIGHT &&
           n[5].style.text_align == SB_ALIGN_RIGHT && n[5].style.text_indent_percent &&
           n[5].style.text_indent == -1234);
    n[1].inline_css = "text-align:center;text-align-last:right";
    n[4].inline_css = "text-align:inherit";
    assert(!sb_style_document(&doc) && n[4].style.text_align == SB_ALIGN_CENTER &&
           n[5].style.text_align == SB_ALIGN_CENTER && n[4].style.text_align_last == SB_ALIGN_RIGHT);
    sb_release(&doc.arena);
}
static void justify_content(sb_view *view) {
    static const struct { const char *value; sb_justify expected; } cases[] = {
        {"normal", SB_JUSTIFY_STRETCH}, {"stretch", SB_JUSTIFY_STRETCH},
        {"start", SB_JUSTIFY_START}, {"flex-start", SB_JUSTIFY_FLEX_START},
        {"left", SB_JUSTIFY_LEFT}, {"initial", SB_JUSTIFY_STRETCH},
        {"unset", SB_JUSTIFY_STRETCH}, {"end", SB_JUSTIFY_END},
        {"flex-end", SB_JUSTIFY_FLEX_END}, {"right", SB_JUSTIFY_RIGHT},
        {"center", SB_JUSTIFY_CENTER}, {"space-between", SB_JUSTIFY_BETWEEN},
        {"space-around", SB_JUSTIFY_AROUND}, {"space-evenly", SB_JUSTIFY_EVENLY}
    };
    sb_node n[5];
    sb_document doc = {.nodes = n, .count = 5};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "div", 1);
    node(&n[3], "style", 0); node(&n[4], NULL, 3); n[3].first = 4;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char declaration[100];
        snprintf(declaration, sizeof declaration, "justify-content:%s", cases[i].value);
        n[1].inline_css = declaration;
        assert(!sb_style_document(&doc));
        assert(n[1].style.justify_content == cases[i].expected &&
               n[2].style.justify_content == SB_JUSTIFY_STRETCH);
    }
    n[1].inline_css = "justify-content:space-around";
    n[2].inline_css = "justify-content:inherit";
    assert(!sb_style_document(&doc) && n[2].style.justify_content == SB_JUSTIFY_AROUND);
    n[2].inline_css = "justify-content:inherit; justify-content:unset";
    assert(!sb_style_document(&doc) && n[2].style.justify_content == SB_JUSTIFY_STRETCH);
    n[2].inline_css = "justify-content:center !important; justify-content:end;"
                      "justify-content:safe center !important; justify-content:space-around center !important";
    assert(!sb_style_document(&doc) && n[2].style.justify_content == SB_JUSTIFY_CENTER);
    n[4].text = "div {justify-content:space-between !important}";
    n[2].inline_css = "justify-content:space-evenly; justify-content:unsafe end";
    assert(!sb_style_document(&doc) && n[2].style.justify_content == SB_JUSTIFY_BETWEEN);
    n[4].text = "";
    n[1].inline_css = "flex-direction:row-reverse; flex-wrap:wrap-reverse;"
                      "align-content:space-around; justify-content:flex-end";
    n[2].inline_css = "flex-flow:inherit; place-content:inherit";
    assert(!sb_style_document(&doc) && n[2].style.flex_reverse && n[2].style.flex_wrap &&
           n[2].style.wrap_reverse && n[2].style.align_content == SB_JUSTIFY_AROUND &&
           n[2].style.justify_content == SB_JUSTIFY_FLEX_END);
    n[2].inline_css = "flex-flow:wrap row-reverse; place-content:center space-between";
    assert(!sb_style_document(&doc) && n[2].style.flex_reverse && n[2].style.flex_wrap &&
           !n[2].style.wrap_reverse && n[2].style.align_content == SB_JUSTIFY_CENTER &&
           n[2].style.justify_content == SB_JUSTIFY_BETWEEN);
    n[2].inline_css = "flex-flow:wrap-reverse; place-content:flex-start";
    assert(!sb_style_document(&doc) && !n[2].style.flex_reverse && n[2].style.flex_wrap &&
           n[2].style.wrap_reverse && n[2].style.align_content == SB_JUSTIFY_FLEX_START &&
           n[2].style.justify_content == SB_JUSTIFY_FLEX_START);
    n[2].inline_css = "flex-direction:row-reverse !important; flex-flow:wrap;"
                      "align-content:end !important; place-content:center right";
    assert(!sb_style_document(&doc) && n[2].style.flex_reverse && n[2].style.flex_wrap &&
           n[2].style.align_content == SB_JUSTIFY_END && n[2].style.justify_content == SB_JUSTIFY_RIGHT);
    n[2].inline_css = "flex-flow:row-reverse wrap; flex-flow:row column; flex-flow:wrap inherit;"
                      "place-content:space-around center; place-content:left center;"
                      "place-content:center unsafe; align-content:safe end";
    assert(!sb_style_document(&doc) && n[2].style.flex_reverse && n[2].style.flex_wrap &&
           !n[2].style.wrap_reverse && n[2].style.align_content == SB_JUSTIFY_AROUND &&
           n[2].style.justify_content == SB_JUSTIFY_CENTER);
    n[2].inline_css = "flex-flow:row-reverse wrap-reverse; flex-flow:unset;"
                      "place-content:space-evenly; place-content:initial";
    assert(!sb_style_document(&doc) && !n[2].style.flex_reverse && !n[2].style.flex_wrap &&
           !n[2].style.wrap_reverse && n[2].style.align_content == SB_JUSTIFY_STRETCH &&
           n[2].style.justify_content == SB_JUSTIFY_STRETCH);
    n[1].inline_css = "display:flex;flex-direction:column-reverse;flex-wrap:wrap-reverse";
    n[2].inline_css = "display:flex;flex-flow:inherit;justify-content:left";
    assert(!sb_style_document(&doc) && n[1].style.flex_row && n[1].style.flex_column &&
           n[1].style.flex_reverse && n[2].style.flex_row && n[2].style.flex_column &&
           n[2].style.flex_reverse && n[2].style.flex_wrap && n[2].style.wrap_reverse &&
           n[2].style.justify_content == SB_JUSTIFY_LEFT);
    n[2].inline_css = "flex-flow:wrap column; justify-content:right";
    assert(!sb_style_document(&doc) && n[2].style.flex_column && !n[2].style.flex_reverse &&
           n[2].style.flex_wrap && !n[2].style.wrap_reverse &&
           n[2].style.justify_content == SB_JUSTIFY_RIGHT);
    n[2].inline_css = "flex-direction:column-reverse !important;flex-flow:row nowrap;"
                      "flex-flow:column column-reverse;flex-direction:column sideways";
    assert(!sb_style_document(&doc) && n[2].style.flex_column && n[2].style.flex_reverse &&
           !n[2].style.flex_wrap);
    n[2].inline_css = "flex-flow:column-reverse wrap;flex-flow:unset";
    assert(!sb_style_document(&doc) && !n[2].style.flex_column && !n[2].style.flex_reverse &&
           !n[2].style.flex_wrap);
    n[1].inline_css = "";
    n[2].inline_css = "";
    n[4].text = "div{flex-direction:column;flex-wrap:wrap}"
                "@media (max-width:400px){div{flex-flow:column-reverse nowrap}}";
    assert(!sb_style_for_viewport(&doc, 300, 100) && n[2].style.flex_column &&
           n[2].style.flex_reverse && !n[2].style.flex_wrap);
    assert(!sb_style_for_viewport(&doc, 500, 100) && n[2].style.flex_column &&
           !n[2].style.flex_reverse && n[2].style.flex_wrap);
    sb_release(&doc.arena);
}
static void gradient_styles(sb_view *view) {
    sb_node n[5];
    sb_document doc = {.nodes = n, .count = 5};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "div", 1);
    node(&n[3], "style", 0); node(&n[4], NULL, 3); n[3].first = 4;
    n[1].inline_css = "background-color:red; background-clip:padding-box;"
                      "background-image:linear-gradient(to right, rgb(255, 0, 0) 0%, "
                      "#00ff00 20px, blue 20px, white)";
    assert(!sb_style_document(&doc));
    assert(n[1].style.has_background && n[1].style.background == 0xff0000 &&
           n[1].style.background_clip == SB_BACKGROUND_PADDING && n[1].style.gradient.count == 4 &&
           !n[1].style.gradient.vertical && n[1].style.gradient.colors[0] == 0xff0000 &&
           n[1].style.gradient.colors[1] == 0x00ff00 && n[1].style.gradient.colors[2] == 0x0000ff &&
           n[1].style.gradient.colors[3] == 0xffffff && n[1].style.gradient.positions[0] == -1 &&
           n[1].style.gradient.positions[1] == 20 && n[1].style.gradient.positions[2] == 20 &&
           n[1].style.gradient.positions[3] == -101 && n[2].style.gradient.count == 0);
    n[2].inline_css = "background:inherit";
    assert(!sb_style_document(&doc) && n[2].style.gradient.count == 4 &&
           n[2].style.gradient.colors[1] == 0x00ff00 && n[2].style.background == 0xff0000 &&
           n[2].style.background_clip == SB_BACKGROUND_PADDING);
    n[2].inline_css = "background-image:inherit; background-color:blue";
    assert(!sb_style_document(&doc) && n[2].style.gradient.count == 4 &&
           n[2].style.background == 0x0000ff);
    n[2].inline_css = "background-image:inherit; background:linear-gradient(red, blue);";
    assert(!sb_style_document(&doc) && n[2].style.gradient.count == 2 &&
           n[2].style.gradient.vertical && n[2].style.gradient.positions[0] == -1 &&
           n[2].style.gradient.positions[1] == -101 && !n[2].style.has_background &&
           n[2].style.background_clip == SB_BACKGROUND_BORDER);
    n[2].inline_css = "background:linear-gradient(to bottom, red 0px, blue 32767px); background:green";
    assert(!sb_style_document(&doc) && !n[2].style.gradient.count && n[2].style.background == 0x008000);
    n[2].inline_css = "background-image:linear-gradient(red,blue) !important; background:green;"
                      "background-image:none";
    assert(!sb_style_document(&doc) && n[2].style.gradient.count == 2 &&
           n[2].style.background == 0x008000);
    n[2].inline_css = "background-image:linear-gradient(red,blue); background-image:none;"
                      "background-image:linear-gradient(red, rgba(1,2,3,bad), blue);"
                      "background:linear-gradient(red 1001%,blue);"
                      "background:linear-gradient(red 0% 25% 50%,blue);"
                      "background:linear-gradient(red 0% 10%,blue 10% 20%,gold 20% 30%,"
                      "green 30% 40%,red 40% 50%,blue 50% 60%,green)";
    assert(!sb_style_document(&doc) && !n[2].style.gradient.count);
    n[2].inline_css = "background-image:linear-gradient(red,blue); background-image:unset;"
                      "background-image:linear-gradient(45degdeg,red,blue);"
                      "background-image:linear-gradient(red 32768px,blue);"
                      "background-image:linear-gradient(red,rgba(0,0,0,));";
    assert(!sb_style_document(&doc) && !n[2].style.gradient.count);
    n[2].inline_css = "background-image:linear-gradient(423.75deg,red,blue);"
                      "background-image:linear-gradient(to top top,red,green);"
                      "background-image:linear-gradient(to bottom right left,red,green);"
                      "background-image:linear-gradient(45,red,green)";
    assert(!sb_style_document(&doc) && n[2].style.gradient.angle == 6375 &&
           !n[2].style.gradient.corner && n[2].style.gradient.colors[1] == 0x0000ff);
    n[2].inline_css = "background-image:linear-gradient(to left,red,blue)";
    assert(!sb_style_document(&doc) && n[2].style.gradient.count == 2 &&
           !n[2].style.gradient.vertical && n[2].style.gradient.reverse);
    n[2].inline_css = "background-image:linear-gradient(red,blue); background-image:initial;"
                      "background-image:linear-gradient(red,red,red,red,red,red,red,red,red,red,red,red,red);";
    assert(!sb_style_document(&doc) && !n[2].style.gradient.count);
    n[2].inline_css = "background-image:linear-gradient(red,blue); background-image:0";
    assert(!sb_style_document(&doc) && n[2].style.gradient.count == 2);
    n[2].inline_css = "background-image:linear-gradient(red 0%,red 10%,red 20%,red 30%,"
                      "red 40%,red 50%,blue 50%,blue 60%,blue 70%,blue 80%,blue 90%,blue 100%)";
    assert(!sb_style_document(&doc) && n[2].style.gradient.count == 12 &&
           n[2].style.gradient.positions[5] == -51 && n[2].style.gradient.positions[6] == -51 &&
           n[2].style.gradient.positions[11] == -101);
    n[2].inline_css = "background-image:linear-gradient(red, gold, green, blue);"
                      "background-image:linear-gradient(red, currentcolor, blue);"
                      "background-image:linear-gradient(red, transparentx, blue)";
    assert(!sb_style_document(&doc) && n[2].style.gradient.count == 4 &&
           n[2].style.gradient.colors[1] == 0xffd700 && n[2].style.gradient.positions[0] == -1 &&
           n[2].style.gradient.positions[1] == INT16_MIN &&
           n[2].style.gradient.positions[2] == INT16_MIN && n[2].style.gradient.positions[3] == -101);
    n[2].inline_css = "background:red; background-clip:content-box;"
                      "background-image:linear-gradient(red,blue); background:initial";
    assert(!sb_style_document(&doc) && !n[2].style.has_background && !n[2].style.gradient.count &&
           n[2].style.background_clip == SB_BACKGROUND_BORDER);
    n[2].inline_css = "background:red; background-clip:padding-box;"
                      "background-image:linear-gradient(red,blue); background:unset";
    assert(!sb_style_document(&doc) && !n[2].style.has_background && !n[2].style.gradient.count &&
           n[2].style.background_clip == SB_BACKGROUND_BORDER);
    n[2].inline_css = "background-image:linear-gradient(red,blue) !important; background:initial";
    assert(!sb_style_document(&doc) && !n[2].style.has_background && n[2].style.gradient.count == 2);
    n[2].inline_css = "background:repeating-linear-gradient(to bottom, red 0, red 20px, "
                      "green 20px, green 40px); background-image:repeating-linear-gradient(red)";
    assert(!sb_style_document(&doc) && n[2].style.gradient.repeating && n[2].style.gradient.vertical &&
           n[2].style.gradient.count == 4 && n[2].style.gradient.positions[0] == 0 &&
           n[2].style.gradient.positions[2] == 20 && n[2].style.gradient.positions[3] == 40);
    n[2].inline_css = "background-image:repeating-linear-gradient(red, blue);"
                      "background-image:linear-gradient(red, blue)";
    assert(!sb_style_document(&doc) && n[2].style.gradient.count == 2 && !n[2].style.gradient.repeating);
    sb_release(&doc.arena);
}
static void item_alignment(sb_view *view) {
    static const struct { const char *value; sb_item_align expected; } cases[] = {
        {"normal", SB_ITEM_STRETCH}, {"stretch", SB_ITEM_STRETCH},
        {"start", SB_ITEM_START}, {"flex-start", SB_ITEM_FLEX_START}, {"self-start", SB_ITEM_START},
        {"end", SB_ITEM_END}, {"flex-end", SB_ITEM_FLEX_END}, {"self-end", SB_ITEM_END},
        {"center", SB_ITEM_CENTER}
    };
    sb_node n[5];
    sb_document doc = {.nodes = n, .count = 5};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "div", 1);
    node(&n[3], "style", 0); node(&n[4], NULL, 3); n[3].first = 4;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char declaration[120];
        snprintf(declaration, sizeof declaration, "align-items:%s;align-self:%s",
                 cases[i].value, cases[i].value);
        n[1].inline_css = declaration;
        assert(!sb_style_document(&doc));
        assert(n[1].style.align_items == cases[i].expected && n[1].style.align_self == cases[i].expected &&
               n[2].style.align_items == SB_ITEM_STRETCH && n[2].style.align_self == SB_ITEM_AUTO);
    }
    n[1].inline_css = "align-items:end; align-self:center";
    n[2].inline_css = "align-items:inherit; align-self:inherit";
    assert(!sb_style_document(&doc) && n[2].style.align_items == SB_ITEM_END &&
           n[2].style.align_self == SB_ITEM_CENTER);
    n[2].inline_css = "align-items:unset; align-self:initial";
    assert(!sb_style_document(&doc) && n[2].style.align_items == SB_ITEM_STRETCH &&
           n[2].style.align_self == SB_ITEM_AUTO);
    n[2].inline_css = "align-items:initial; align-self:unset";
    assert(!sb_style_document(&doc) && n[2].style.align_items == SB_ITEM_STRETCH &&
           n[2].style.align_self == SB_ITEM_AUTO);
    n[2].inline_css = "align-items:end !important; align-items:auto !important; align-items:center;"
                      "align-self:auto !important; align-self:safe end !important; align-self:end";
    assert(!sb_style_document(&doc) && n[2].style.align_items == SB_ITEM_END &&
           n[2].style.align_self == SB_ITEM_AUTO);
    n[4].text = "div {align-items:center !important; align-self:flex-start !important}";
    n[2].inline_css = "align-items:end; align-self:unsafe center; align-self:baseline";
    assert(!sb_style_document(&doc) && n[2].style.align_items == SB_ITEM_CENTER &&
           n[2].style.align_self == SB_ITEM_FLEX_START);
    n[4].text = "";
    n[0].inline_css = "place-items:end start; place-self:center end";
    n[1].inline_css = "place-items:inherit; place-self:inherit";
    n[2].inline_css = "";
    assert(!sb_style_document(&doc) && n[1].style.align_items == SB_ITEM_END &&
           n[1].style.justify_items == SB_ITEM_START && n[1].style.align_self == SB_ITEM_CENTER &&
           n[1].style.justify_self == SB_ITEM_END && n[2].style.justify_items == SB_ITEM_STRETCH &&
           n[2].style.justify_self == SB_ITEM_AUTO);
    n[1].inline_css = "place-items:center; place-self:start right; justify-items:left";
    assert(!sb_style_document(&doc) && n[1].style.align_items == SB_ITEM_CENTER &&
           n[1].style.justify_items == SB_ITEM_START && n[1].style.align_self == SB_ITEM_START &&
           n[1].style.justify_self == SB_ITEM_END);
    n[1].inline_css = "align-items:end !important; place-items:center right;"
                      "justify-self:left !important; place-self:end center";
    assert(!sb_style_document(&doc) && n[1].style.align_items == SB_ITEM_END &&
           n[1].style.justify_items == SB_ITEM_END && n[1].style.align_self == SB_ITEM_END &&
           n[1].style.justify_self == SB_ITEM_START);
    n[1].inline_css = "place-items:end center; place-items:start inherit; place-items:left;"
                      "place-self:center right; place-self:auto bogus";
    assert(!sb_style_document(&doc) && n[1].style.align_items == SB_ITEM_END &&
           n[1].style.justify_items == SB_ITEM_CENTER && n[1].style.align_self == SB_ITEM_CENTER &&
           n[1].style.justify_self == SB_ITEM_END);
    n[1].inline_css = "place-items:unset; place-self:initial";
    assert(!sb_style_document(&doc) && n[1].style.align_items == SB_ITEM_STRETCH &&
           n[1].style.justify_items == SB_ITEM_STRETCH && n[1].style.align_self == SB_ITEM_AUTO &&
           n[1].style.justify_self == SB_ITEM_AUTO);
    sb_release(&doc.arena);
}
static void float_styles(sb_view *view) {
    static const struct { const char *name; sb_float side; } values[] = {
        {"none", SB_FLOAT_NONE}, {"left", SB_FLOAT_LEFT}, {"right", SB_FLOAT_RIGHT},
        {"inline-start", SB_FLOAT_LEFT}, {"inline-end", SB_FLOAT_RIGHT},
        {"initial", SB_FLOAT_NONE}, {"unset", SB_FLOAT_NONE}
    };
    sb_node n[10];
    sb_document doc = {.nodes = n, .count = 10};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "span", 1);
    node(&n[3], "span", 1); node(&n[4], "span", 1); node(&n[5], "span", 1);
    node(&n[6], "div", 0); node(&n[7], "span", 6); node(&n[8], "style", 0);
    node(&n[9], NULL, 8); n[8].first = 9;
    for (size_t i = 0; i < sizeof values / sizeof values[0]; ++i) {
        char declaration[100];
        snprintf(declaration, sizeof declaration, "float:%s;clear:%s", values[i].name, values[i].name);
        n[1].inline_css = declaration;
        assert(!sb_style_document(&doc));
        assert(n[1].style.float_side == values[i].side && n[1].style.clear_side == values[i].side &&
               n[2].style.float_side == SB_FLOAT_NONE && n[2].style.clear_side == SB_FLOAT_NONE);
    }
    n[1].inline_css = "float:right;clear:both";
    n[2].inline_css = "float:inherit;clear:inherit";
    n[3].inline_css = "float:left;position:absolute";
    n[4].inline_css = "float:right;display:none";
    n[6].inline_css = "display:flex";
    n[7].inline_css = "float:right";
    assert(!sb_style_document(&doc) && n[1].style.clear_side == SB_FLOAT_BOTH &&
           n[2].style.float_side == SB_FLOAT_RIGHT && n[2].style.clear_side == SB_FLOAT_BOTH &&
           n[2].style.display == SB_BLOCK && n[3].style.position == SB_ABSOLUTE &&
           n[3].style.float_side == SB_FLOAT_NONE && n[3].style.display == SB_BLOCK &&
           n[4].style.display == SB_NONE && n[6].style.flex_row && n[7].style.display == SB_BLOCK);
    n[2].inline_css = "float:left !important;float:both !important;float:right;"
                      "clear:both;clear:inline-end;clear:sideways";
    assert(!sb_style_document(&doc) && n[2].style.float_side == SB_FLOAT_LEFT &&
           n[2].style.clear_side == SB_FLOAT_RIGHT);
    n[7].inline_css = "display:flow-root;display:flow-root invalid";
    assert(!sb_style_document(&doc) && n[7].style.display == SB_BLOCK && n[7].style.flow_root &&
           !n[7].style.flex_row && !n[7].style.grid);
    n[7].inline_css = "display:flow-root;display:block";
    assert(!sb_style_document(&doc) && n[7].style.display == SB_BLOCK && !n[7].style.flow_root);
    n[7].inline_css = "display:flow-root;display:none";
    assert(!sb_style_document(&doc) && n[7].style.display == SB_NONE && !n[7].style.flow_root);
    n[7].inline_css = "display:flow-root !important;display:block";
    assert(!sb_style_document(&doc) && n[7].style.display == SB_BLOCK && n[7].style.flow_root);
    n[9].text = "span {float:right !important;clear:left !important}";
    n[2].inline_css = "float:left;clear:both";
    assert(!sb_style_document(&doc) && n[2].style.float_side == SB_FLOAT_RIGHT &&
           n[2].style.clear_side == SB_FLOAT_LEFT);
    sb_release(&doc.arena);
}
static void minimum_sizes(sb_view *view) {
    sb_node n[6];
    sb_document doc = {.nodes = n, .count = 6};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "span", 1);
    node(&n[3], "style", 0); node(&n[4], NULL, 3); n[3].first = 4;
    node(&n[5], "span", 2);
    n[5].inline_css = "font-size:16px;min-width:inherit";
    n[0].inline_css = "font-size:20px";
    n[1].inline_css = "min-width:1.5em; min-height:.5rem; font-size:12px";
    n[2].inline_css = "font-size:40px; min-width:inherit; min-height:inherit";
    assert(!sb_style_document(&doc) && n[1].style.min_width == 18 && n[1].style.min_height == 10 &&
           n[2].style.min_width == 18 && n[2].style.min_height == 10);
    n[1].inline_css = "min-width:+1.25ch; min-height:0px; font-size:12px";
    assert(!sb_style_document(&doc) && n[1].style.min_width == (SB_WIDTH_CH | 125) &&
           n[1].style.min_height == INT_MIN && n[2].style.min_width == (SB_WIDTH_CH | 125) &&
           n[2].style.min_height == INT_MIN && !n[1].style.min_width_font &&
           n[2].style.min_width_font == 12 && n[5].style.min_width_font == 12);
    n[2].inline_css = "font-size:40px; min-width:2ch";
    assert(!sb_style_document(&doc) && !n[2].style.min_width_font &&
           n[5].style.min_width == (SB_WIDTH_CH | 200) && n[5].style.min_width_font == 40);
    n[2].inline_css = "font-size:40px; min-width:inherit; min-height:inherit";
    n[1].inline_css = "min-width:25%;min-height:7px;min-width:-1px;min-width:1001%;"
                      "min-height:2ch;min-height:10%;min-height:2.5px;min-height:2..5px";
    assert(!sb_style_document(&doc) && n[1].style.min_width == -25 && n[1].style.min_height == 3 &&
           !n[2].style.min_width_font && !n[5].style.min_width_font);
    n[1].inline_css = "min-width:0ch; min-height:0em";
    assert(!sb_style_document(&doc) && n[1].style.min_width == INT_MIN && n[1].style.min_height == INT_MIN);
    n[1].inline_css = "min-width:5px;min-height:8px;min-width:auto;min-height:unset";
    assert(!sb_style_document(&doc) && !n[1].style.min_width && !n[1].style.min_height);
    n[1].inline_css = "min-width:5px;min-height:8px;min-width:initial;min-height:auto";
    assert(!sb_style_document(&doc) && !n[1].style.min_width && !n[1].style.min_height);
    n[4].text = "@media (min-width:400px){div{min-width:15px !important;min-height:17px}}";
    n[1].inline_css = "min-width:20px;min-height:23px !important";
    assert(!sb_style_for_viewport(&doc, 399, 100) && n[1].style.min_width == 20 &&
           n[1].style.min_height == 23);
    assert(!sb_style_for_viewport(&doc, 400, 100) && n[1].style.min_width == 15 &&
           n[1].style.min_height == 23);
    n[4].text = "";
    n[1].inline_css = "width:fit-content; height:fit-content; min-width:fit-content;"
                      "max-width:fit-content";
    assert(!sb_style_document(&doc) && n[1].style.fit_content_width && !n[1].style.width &&
           !n[1].style.height && !n[1].style.min_width && !n[1].style.max_width);
    n[1].inline_css = "width:fit-content; width:10px";
    assert(!sb_style_document(&doc) && !n[1].style.fit_content_width && n[1].style.width == 10);
    n[1].inline_css = "width:fit-content; width:auto";
    assert(!sb_style_document(&doc) && !n[1].style.fit_content_width && !n[1].style.width);
    n[1].inline_css = "width:fit-content; width:fit-content(5px); width:bogus";
    assert(!sb_style_document(&doc) && n[1].style.fit_content_width && !n[1].style.width);
    n[1].inline_css = "width:fit-content !important; width:10px";
    assert(!sb_style_document(&doc) && n[1].style.fit_content_width && !n[1].style.width);
    n[1].inline_css = "width:fit-content; width:0";
    assert(!sb_style_document(&doc) && !n[1].style.fit_content_width && n[1].style.width == INT_MIN);
    n[1].inline_css = "width:min-content;width:bogus;width:min-content(5px)";
    assert(!sb_style_document(&doc) && n[1].style.min_content_width && !n[1].style.width &&
           !n[1].style.max_content_width && !n[1].style.fit_content_width);
    n[1].inline_css = "width:min-content !important;width:max-content";
    assert(!sb_style_document(&doc) && n[1].style.min_content_width && !n[1].style.max_content_width);
    n[1].inline_css = "width:min-content;width:fit-content";
    assert(!sb_style_document(&doc) && !n[1].style.min_content_width && n[1].style.fit_content_width);
    n[1].inline_css = "width:max-content;width:min-content";
    assert(!sb_style_document(&doc) && n[1].style.min_content_width && !n[1].style.max_content_width);
    n[1].inline_css = "width:min-content"; n[2].inline_css = "width:inherit"; n[5].inline_css = "width:inherit";
    assert(!sb_style_document(&doc) && n[2].style.min_content_width && n[5].style.min_content_width &&
           !n[2].style.width && !n[2].style.width_font);
    n[2].inline_css = "width:inherit;width:auto";
    assert(!sb_style_document(&doc) && !n[2].style.min_content_width && !n[2].style.width);
    n[2].inline_css = "width:inherit !important;width:2ch";
    assert(!sb_style_document(&doc) && n[2].style.min_content_width && !n[2].style.width);
    n[1].inline_css = "width:min-content;width:unset";
    assert(!sb_style_document(&doc) && !n[1].style.min_content_width && !n[1].style.width);
    n[1].inline_css = "width:min-content;width:initial";
    assert(!sb_style_document(&doc) && !n[1].style.min_content_width && !n[1].style.width);
    n[1].inline_css = "width:min-content;width:2ch;font-size:12px"; n[2].inline_css = "width:inherit;font-size:40px";
    assert(!sb_style_document(&doc) && !n[1].style.min_content_width && !n[2].style.min_content_width &&
           n[2].style.width == (SB_WIDTH_CH | 200) && n[2].style.width_font == 12);
    n[1].inline_css = "width:2ch;width:min-content";
    assert(!sb_style_document(&doc) && n[1].style.min_content_width && !n[1].style.width_font &&
           n[2].style.min_content_width && !n[2].style.width_font);
    n[2].inline_css = ""; n[5].inline_css = "";
    n[1].inline_css = "width:max-content; width:bogus; width:max-content(5px)";
    assert(!sb_style_document(&doc) && n[1].style.max_content_width &&
           !n[1].style.fit_content_width && !n[1].style.width);
    n[1].inline_css = "width:max-content !important;width:fit-content";
    assert(!sb_style_document(&doc) && n[1].style.max_content_width && !n[1].style.fit_content_width);
    n[1].inline_css = "width:max-content;width:fit-content";
    assert(!sb_style_document(&doc) && !n[1].style.max_content_width && n[1].style.fit_content_width);
    n[1].inline_css = "width:fit-content;width:max-content";
    assert(!sb_style_document(&doc) && n[1].style.max_content_width && !n[1].style.fit_content_width);
    n[1].inline_css = "width:max-content;width:10px";
    assert(!sb_style_document(&doc) && !n[1].style.max_content_width && n[1].style.width == 10);
    n[1].inline_css = "width:max-content;width:unset";
    assert(!sb_style_document(&doc) && !n[1].style.max_content_width && !n[1].style.width);
    n[1].inline_css = "width:max-content;width:initial";
    assert(!sb_style_document(&doc) && !n[1].style.max_content_width && !n[1].style.width);
    n[1].inline_css = "width:max-content"; n[2].inline_css = "width:inherit"; n[5].inline_css = "width:inherit";
    assert(!sb_style_document(&doc) && n[2].style.max_content_width && n[5].style.max_content_width &&
           !n[2].style.fit_content_width && !n[2].style.width);
    n[1].inline_css = "width:fit-content";
    assert(!sb_style_document(&doc) && n[2].style.fit_content_width && n[5].style.fit_content_width &&
           !n[2].style.max_content_width);
    n[1].inline_css = "width:12.5%";
    assert(!sb_style_document(&doc) && n[2].style.width == -2250 && n[5].style.width == -2250 &&
           !n[2].style.fit_content_width && !n[2].style.max_content_width);
    n[1].inline_css = "width:2ch;font-size:12px"; n[2].inline_css = "width:inherit;font-size:40px";
    assert(!sb_style_document(&doc) && n[1].style.width_font == 0 &&
           n[2].style.width == (SB_WIDTH_CH | 200) && n[2].style.width_font == 12 &&
           n[5].style.width == (SB_WIDTH_CH | 200) && n[5].style.width_font == 12);
    n[2].inline_css = "width:3ch;font-size:40px";
    assert(!sb_style_document(&doc) && n[2].style.width_font == 0 && n[5].style.width_font == 40);
    n[2].inline_css = "width:inherit;width:20px";
    assert(!sb_style_document(&doc) && !n[2].style.width_font && n[5].style.width == 20 && !n[5].style.width_font);
    n[1].inline_css = "width:max-content"; n[2].inline_css = "width:inherit;width:auto";
    assert(!sb_style_document(&doc) && !n[2].style.width && !n[2].style.max_content_width);
    n[2].inline_css = "width:inherit !important;width:10px";
    assert(!sb_style_document(&doc) && n[2].style.max_content_width);
    sb_release(&doc.arena);
}
static void order_values(sb_view *view) {
    sb_node n[5];
    sb_document doc = {.nodes = n, .count = 5};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "span", 1);
    node(&n[3], "style", 0); node(&n[4], NULL, 3); n[3].first = 4;
    n[1].inline_css = "order:-2147483648";
    assert(!sb_style_document(&doc) && n[1].style.order == INT_MIN && !n[2].style.order);
    n[2].inline_css = "order:inherit";
    assert(!sb_style_document(&doc) && n[2].style.order == INT_MIN);
    n[1].inline_css = "order:+2147483647;order:2147483648;order:-2147483649;"
                      "order:99999999999999999999999999999";
    assert(!sb_style_document(&doc) && n[1].style.order == INT_MAX && n[2].style.order == INT_MAX);
    n[2].inline_css = "order:inherit;order:initial";
    assert(!sb_style_document(&doc) && n[2].style.order == 0);
    n[2].inline_css = "order:inherit;order:unset";
    assert(!sb_style_document(&doc) && n[2].style.order == 0);
    n[2].inline_css = "order:+7;order:--1;order:-+1;order:1.0;order:2px;order:1e2";
    assert(!sb_style_document(&doc) && n[2].style.order == 7);
    n[2].inline_css = "order:inherit !important;order:2";
    assert(!sb_style_document(&doc) && n[2].style.order == INT_MAX);
    n[4].text = "span{order:-8 !important} @media (min-width:400px){span{order:3 !important}}";
    n[2].inline_css = "order:4";
    assert(!sb_style_for_viewport(&doc, 399, 100) && n[2].style.order == -8);
    assert(!sb_style_for_viewport(&doc, 400, 100) && n[2].style.order == 3);
    sb_release(&doc.arena);
}
static void z_index_values(sb_view *view) {
    sb_node n[6];
    sb_document doc = {.nodes = n, .count = 6};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "span", 1);
    node(&n[3], "span", 2); node(&n[4], "style", 0); node(&n[5], NULL, 4);
    n[4].first = 5;
    n[0].inline_css = "z-index:inherit";
    assert(!sb_style_document(&doc) && !n[0].style.z_index_set && !n[1].style.z_index_set);
    n[1].inline_css = "z-index:-2147483648";
    n[2].inline_css = n[3].inline_css = "z-index:inherit";
    assert(!sb_style_document(&doc) && n[1].style.z_index_set && n[1].style.z_index == INT_MIN &&
           n[2].style.z_index_set && n[2].style.z_index == INT_MIN &&
           n[3].style.z_index_set && n[3].style.z_index == INT_MIN);
    n[1].inline_css = "z-index:auto";
    assert(!sb_style_document(&doc) && !n[1].style.z_index_set && !n[2].style.z_index_set &&
           !n[3].style.z_index_set);
    n[1].inline_css = "z-index:0";
    assert(!sb_style_document(&doc) && n[1].style.z_index_set && n[2].style.z_index_set &&
           n[3].style.z_index_set && !n[3].style.z_index);
    n[1].inline_css = "z-index:+2147483647";
    assert(!sb_style_document(&doc) && n[2].style.z_index == INT_MAX);
    n[1].inline_css = "z-index:2147483648";
    assert(!sb_style_document(&doc) && n[1].style.z_index == INT_MAX);
    n[1].inline_css = "z-index:-2147483649";
    assert(!sb_style_document(&doc) && n[1].style.z_index == INT_MIN && n[2].style.z_index == INT_MIN);
    n[1].inline_css = "z-index:999999999999999999999999999999999999";
    assert(!sb_style_document(&doc) && n[1].style.z_index == INT_MAX);
    n[1].inline_css = "z-index:-999999999999999999999999999999999999";
    assert(!sb_style_document(&doc) && n[1].style.z_index == INT_MIN);
    n[1].inline_css = "z-index:7;z-index:999999999999999999999px;z-index:--1;"
                      "z-index:-+2;z-index:1.0;z-index:1e2;z-index:+";
    assert(!sb_style_document(&doc) && n[1].style.z_index == 7);
    n[1].inline_css = "z-index:5 !important;z-index:auto;z-index:inherit";
    assert(!sb_style_document(&doc) && n[1].style.z_index_set && n[1].style.z_index == 5);
    n[2].inline_css = "z-index:inherit !important;z-index:initial";
    assert(!sb_style_document(&doc) && n[2].style.z_index_set && n[2].style.z_index == 5);
    n[2].inline_css = "z-index:inherit;z-index:initial";
    assert(!sb_style_document(&doc) && !n[2].style.z_index_set && !n[3].style.z_index_set);
    n[2].inline_css = "z-index:0;z-index:unset";
    assert(!sb_style_document(&doc) && !n[2].style.z_index_set);
    n[1].inline_css = ""; n[2].inline_css = "";
    n[5].text = "div{z-index:-2147483648 !important}"
                "@media (min-width:400px){div{z-index:2147483648 !important}}";
    assert(!sb_style_for_viewport(&doc, 399, 100) && n[1].style.z_index == INT_MIN);
    assert(!sb_style_for_viewport(&doc, 400, 100) && n[1].style.z_index == INT_MAX);
    sb_release(&doc.arena);
}
static void fractional_widths(sb_view *view) {
    sb_node n[6];
    sb_document doc = {.nodes = n, .count = 6};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "span", 1);
    node(&n[3], "span", 2); node(&n[4], "style", 0); node(&n[5], NULL, 4);
    n[4].first = 5;
    n[1].inline_css = "font-size:12px;min-width:2ch";
    n[2].inline_css = n[3].inline_css = "min-width:inherit";
    assert(!sb_style_document(&doc) && n[2].style.min_width_font == 12 && n[3].style.min_width_font == 12);
    n[1].inline_css = "width:12.50%;min-width:.01%;max-width:999.99%";
    assert(!sb_style_document(&doc) && n[1].style.width == -2250 && n[1].style.min_width == -1001 &&
           n[1].style.max_width == -100999 && n[2].style.min_width == -1001 &&
           n[3].style.min_width == -1001 && !n[2].style.min_width_font && !n[3].style.min_width_font);
    n[1].inline_css = "width:1000.00%;min-width:+1.00%;max-width:-0.00%";
    assert(!sb_style_document(&doc) && n[1].style.width == -1000 && n[1].style.min_width == -1 &&
           n[1].style.max_width == INT_MIN && n[2].style.min_width == -1);
    n[1].inline_css = "width:17.25%;width:1000.01%;width:17.251%;width:-.01%;width:-+1%;"
                      "min-width:1.23%;min-width:.001%;min-width:1%junk;"
                      "max-width:2.34%;max-width:2.341%;max-width:1%%;max-width:bogus";
    assert(!sb_style_document(&doc) && n[1].style.width == -2725 &&
           n[1].style.min_width == -1123 && n[1].style.max_width == -1234);
    n[1].inline_css = "width:fit-content !important;width:12.5%";
    assert(!sb_style_document(&doc) && n[1].style.fit_content_width && !n[1].style.width);
    n[1].inline_css = "width:fit-content !important;width:12.5% !important";
    assert(!sb_style_document(&doc) && !n[1].style.fit_content_width && n[1].style.width == -2250);
    n[1].inline_css = "width:12.5%;width:2ch;min-width:0%;max-width:0px";
    assert(!sb_style_document(&doc) && n[1].style.width == (SB_WIDTH_CH | 200) &&
           n[1].style.min_width == INT_MIN && n[1].style.max_width == INT_MIN);
    n[1].inline_css = "";
    n[5].text = "div{width:12.5% !important}@media (min-width:400px){div{width:37.25% !important}}";
    assert(!sb_style_for_viewport(&doc, 399, 100) && n[1].style.width == -2250);
    assert(!sb_style_for_viewport(&doc, 400, 100) && n[1].style.width == -4725);
    sb_release(&doc.arena);
}
static void percentage_heights(sb_view *view) {
    sb_node n[6];
    sb_document doc = {.nodes = n, .count = 6};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "span", 1);
    node(&n[3], "span", 2); node(&n[4], "style", 0); node(&n[5], NULL, 4);
    n[4].first = 5;
    n[0].inline_css = "height:inherit;min-height:inherit;max-height:inherit";
    n[1].inline_css = "height:50.5%;min-height:0%;max-height:1000%";
    n[2].inline_css = n[3].inline_css = "height:inherit;min-height:inherit;max-height:inherit";
    assert(!sb_style_document(&doc));
    assert(!n[0].style.height && !n[0].style.min_height && !n[0].style.max_height);
    for (int i = 1; i <= 3; ++i)
        assert(n[i].style.height == -5051 && n[i].style.min_height == -1 &&
               n[i].style.max_height == -100001);
    n[1].inline_css = "height:-0%;min-height:-0.00%;max-height:-0.0000%";
    assert(!sb_style_document(&doc) && n[1].style.height == -1 && n[1].style.min_height == -1 &&
           n[1].style.max_height == -1 && n[2].style.height == -1);
    n[1].inline_css = "height:0px;min-height:0%;max-height:0px";
    assert(!sb_style_document(&doc) && n[1].style.height == INT_MIN && n[1].style.min_height == -1 &&
           n[1].style.max_height == INT_MIN && n[2].style.height == INT_MIN && n[2].style.min_height == -1);
    n[1].inline_css = "font-size:12px;height:2em;min-height:1em;max-height:3em";
    n[2].inline_css = "font-size:20px;height:inherit;min-height:inherit;max-height:inherit";
    assert(!sb_style_document(&doc) && n[2].style.height == 24 && n[2].style.min_height == 12 &&
           n[2].style.max_height == 36 && n[3].style.height == 24);
    n[2].inline_css = "height:inherit;height:initial;min-height:inherit;min-height:unset;"
                      "max-height:inherit;max-height:initial";
    assert(!sb_style_document(&doc) && !n[2].style.height && !n[2].style.min_height &&
           !n[2].style.max_height && !n[3].style.height);
    n[2].inline_css = "height:+.01%;min-height:1.2300%;max-height:1000.00%";
    assert(!sb_style_document(&doc) && n[2].style.height == -2 && n[2].style.min_height == -124 &&
           n[2].style.max_height == -100001);
    n[2].inline_css = "height:25%;height:-1%;height:1000.01%;height:1.234%;height:--1%;"
                      "min-height:4px;min-height:-.01%;min-height:0.001%;"
                      "max-height:7px;max-height:1001%;max-height:1%junk;max-height:auto";
    assert(!sb_style_document(&doc) && n[2].style.height == -2501 &&
           n[2].style.min_height == 4 && n[2].style.max_height == 7);
    n[2].inline_css = "height:3% !important;height:4px;min-height:0%;min-height:auto;"
                      "max-height:1%;max-height:none";
    assert(!sb_style_document(&doc) && n[2].style.height == -301 &&
           !n[2].style.min_height && !n[2].style.max_height);
    n[2].inline_css = "";
    n[5].text = "span{height:5% !important}@media (min-width:400px){span{height:7.25% !important}}";
    assert(!sb_style_for_viewport(&doc, 399, 100) && n[2].style.height == -501);
    assert(!sb_style_for_viewport(&doc, 400, 100) && n[2].style.height == -726);
    sb_release(&doc.arena);
}
static void inset_values(sb_view *view) {
    sb_node n[6];
    sb_document doc = {.nodes = n, .count = 6};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "span", 1);
    node(&n[3], "span", 2); node(&n[4], "style", 0); node(&n[5], NULL, 4);
    n[4].first = 5;
    n[0].inline_css = "inset:inherit";
    n[1].inline_css = "font-size:12px;inset:12.5% auto -3.25% 2em";
    n[2].inline_css = "font-size:20px;inset:inherit";
    n[3].inline_css = "inset:inherit";
    assert(!sb_style_document(&doc));
    assert(!n[0].style.inset_mask && n[1].style.inset_mask == 13 && n[1].style.inset_percent == 5 &&
           n[1].style.inset[0] == 1250 && n[1].style.inset[2] == -325 && n[1].style.inset[3] == 24);
    for (int i = 2; i <= 3; ++i)
        assert(n[i].style.inset_mask == 13 && n[i].style.inset_percent == 5 &&
               n[i].style.inset[0] == 1250 && n[i].style.inset[2] == -325 && n[i].style.inset[3] == 24);
    n[2].inline_css = "inset:inherit;top:initial;right:0%;bottom:unset;left:inherit";
    assert(!sb_style_document(&doc) && n[2].style.inset_mask == 10 && n[2].style.inset_percent == 2 &&
           !n[2].style.inset[1] && n[2].style.inset[3] == 24);
    n[2].inline_css = "inset:1000% -1000% +.01% -0%";
    assert(!sb_style_document(&doc) && n[2].style.inset_mask == 15 && n[2].style.inset_percent == 15 &&
           n[2].style.inset[0] == 100000 && n[2].style.inset[1] == -100000 &&
           n[2].style.inset[2] == 1 && !n[2].style.inset[3]);
    n[2].inline_css = "inset:1px 2% 3px;top:4% !important;"
                      "inset:5px 6% 7px bogus !important; inset:1px 2px 3px 4px 5px !important;"
                      "inset:inherit 1px !important;top:1000.01% !important;"
                      "top:1.234% !important;top:-+2% !important;right:--1% !important";
    assert(!sb_style_document(&doc) && n[2].style.inset_mask == 15 && n[2].style.inset_percent == 11 &&
           n[2].style.inset[0] == 400 && n[2].style.inset[1] == 200 &&
           n[2].style.inset[2] == 3 && n[2].style.inset[3] == 200);
    n[2].inline_css = "inset:10%;left:auto;right:initial;bottom:unset";
    assert(!sb_style_document(&doc) && n[2].style.inset_mask == 1 && n[2].style.inset_percent == 1 &&
           n[2].style.inset[0] == 1000);
    n[2].inline_css = "inset:3% auto";
    assert(!sb_style_document(&doc) && n[2].style.inset_mask == 5 && n[2].style.inset_percent == 5 &&
           n[2].style.inset[0] == 300 && n[2].style.inset[2] == 300);
    n[2].inline_css = "inset:1.2300%";
    assert(!sb_style_document(&doc) && n[2].style.inset_percent == 15 && n[2].style.inset[0] == 123);
    n[2].inline_css = "inset:auto;top:2.54cm;right:0%";
    assert(!sb_style_document(&doc) && n[2].style.inset_mask == 3 && n[2].style.inset_percent == 2 &&
           n[2].style.inset[0] == 96 && !n[2].style.inset[1]);
    n[2].inline_css = "";
    n[5].text = "span{inset:1% !important}@media (min-width:400px){span{left:-2.5% !important}}";
    assert(!sb_style_for_viewport(&doc, 399, 100) && n[2].style.inset_percent == 15 &&
           n[2].style.inset[3] == 100);
    assert(!sb_style_for_viewport(&doc, 400, 100) && n[2].style.inset_percent == 15 &&
           n[2].style.inset[3] == -250);
    sb_release(&doc.arena);
}
static void fractional_flex_factors(sb_view *view) {
    sb_node n[5];
    sb_document doc = {.nodes = n, .count = 5};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "span", 1);
    node(&n[3], "style", 0); node(&n[4], NULL, 3); n[3].first = 4;
    n[1].inline_css = "flex-grow:.25;flex-shrink:1.125";
    n[2].inline_css = "flex-grow:inherit;flex-shrink:inherit";
    assert(!sb_style_document(&doc) && n[1].style.flex == 2500 && n[1].style.flex_shrink == 11250 &&
           n[2].style.flex == 2500 && n[2].style.flex_shrink == 11250);
    n[1].inline_css = "flex:.25 .5 12.5%";
    n[2].inline_css = "flex:inherit";
    assert(!sb_style_document(&doc) && n[2].style.flex == 2500 && n[2].style.flex_shrink == 5000 &&
           n[2].style.flex_basis == -2250);
    n[2].inline_css = "flex-grow:+32767.0000;flex-shrink:.0001";
    assert(!sb_style_document(&doc) && n[2].style.flex == 32767 * SB_FLEX_ONE && n[2].style.flex_shrink == 1);
    n[2].inline_css = "flex:-0.0000 +0.00000 -0.0000";
    assert(!sb_style_document(&doc) && !n[2].style.flex && !n[2].style.flex_shrink &&
           n[2].style.flex_basis == INT_MIN);
    n[2].inline_css = "flex:.25";
    assert(!sb_style_document(&doc) && n[2].style.flex == 2500 &&
           n[2].style.flex_shrink == SB_FLEX_ONE && n[2].style.flex_basis == INT_MIN + 1);
    n[2].inline_css = "flex:2 3 20px;flex:.5 .25 30px;flex:1.00001 1 10px !important;"
                      "flex:-.01 1 10px !important;flex:32767.0001 1 10px !important;"
                      "flex-grow:1.00001 !important;flex-shrink:1. !important;flex-grow:1e-2 !important";
    assert(!sb_style_document(&doc) && n[2].style.flex == 5000 && n[2].style.flex_shrink == 2500 &&
           n[2].style.flex_basis == 30);
    n[2].inline_css = "flex-grow:.25 !important;flex:2 .75 12.5%";
    assert(!sb_style_document(&doc) && n[2].style.flex == 2500 && n[2].style.flex_shrink == 7500 &&
           n[2].style.flex_basis == -2250);
    n[2].inline_css = "flex:.25 .5 12px;flex:initial";
    assert(!sb_style_document(&doc) && !n[2].style.flex && n[2].style.flex_shrink == SB_FLEX_ONE &&
           !n[2].style.flex_basis);
    n[2].inline_css = "flex-grow:inherit;flex-shrink:unset";
    assert(!sb_style_document(&doc) && n[2].style.flex == 2500 && n[2].style.flex_shrink == SB_FLEX_ONE);
    n[2].inline_css = "";
    n[4].text = "span{flex-grow:.25 !important}@media (min-width:400px){span{flex-grow:.75 !important}}";
    assert(!sb_style_for_viewport(&doc, 399, 100) && n[2].style.flex == 2500);
    assert(!sb_style_for_viewport(&doc, 400, 100) && n[2].style.flex == 7500);
    sb_release(&doc.arena);
}
static void flex_components(sb_view *view) {
    sb_node n[5];
    sb_document doc = {.nodes = n, .count = 5};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "div", 0); node(&n[2], "span", 1);
    node(&n[3], "style", 0); node(&n[4], NULL, 3); n[3].first = 4;
    assert(!sb_style_document(&doc) && n[1].style.flex == 0 && n[1].style.flex_shrink == SB_FLEX_ONE &&
           n[1].style.flex_basis == 0);
    n[1].inline_css = "flex:2 3 25%";
    n[2].inline_css = "flex:inherit";
    assert(!sb_style_document(&doc) && n[1].style.flex == 2 * SB_FLEX_ONE && n[1].style.flex_shrink == 3 * SB_FLEX_ONE &&
           n[1].style.flex_basis == -25 && n[2].style.flex == 2 * SB_FLEX_ONE && n[2].style.flex_shrink == 3 * SB_FLEX_ONE &&
           n[2].style.flex_basis == -25);
    n[2].inline_css = "flex-grow:inherit;flex-shrink:inherit;flex-basis:inherit";
    assert(!sb_style_document(&doc) && n[2].style.flex == 2 * SB_FLEX_ONE && n[2].style.flex_shrink == 3 * SB_FLEX_ONE &&
           n[2].style.flex_basis == -25);
    n[2].inline_css = "flex:1;flex-grow:0;flex-shrink:0;flex-basis:0px";
    assert(!sb_style_document(&doc) && !n[2].style.flex && !n[2].style.flex_shrink &&
           n[2].style.flex_basis == INT_MIN);
    n[2].inline_css = "flex:0 0 0%;flex-basis:0;flex-basis:0%";
    assert(!sb_style_document(&doc) && n[2].style.flex_basis == INT_MIN + 1);
    n[2].inline_css = "flex:auto";
    assert(!sb_style_document(&doc) && n[2].style.flex == SB_FLEX_ONE && n[2].style.flex_shrink == SB_FLEX_ONE &&
           !n[2].style.flex_basis);
    n[2].inline_css = "flex:none";
    assert(!sb_style_document(&doc) && !n[2].style.flex && !n[2].style.flex_shrink &&
           !n[2].style.flex_basis);
    n[2].inline_css = "flex:10px 2 3";
    assert(!sb_style_document(&doc) && n[2].style.flex == 2 * SB_FLEX_ONE && n[2].style.flex_shrink == 3 * SB_FLEX_ONE &&
           n[2].style.flex_basis == 10);
    n[2].inline_css = "flex:2 3 20px;flex:1 2px 3;flex:1 1 32768px;flex:1 2 -1%;"
                      "flex-grow:32768;flex-shrink:-1;flex-basis:1.5px;flex-basis:1..5px";
    assert(!sb_style_document(&doc) && n[2].style.flex == 2 * SB_FLEX_ONE && n[2].style.flex_shrink == 3 * SB_FLEX_ONE &&
           n[2].style.flex_basis == 2);
    n[2].inline_css = "flex:2 3 20px;flex-grow:4 !important;flex:5 6 30px;"
                      "flex-basis:0% !important;flex:7 8 40px";
    assert(!sb_style_document(&doc) && n[2].style.flex == 4 * SB_FLEX_ONE && n[2].style.flex_shrink == 8 * SB_FLEX_ONE &&
           n[2].style.flex_basis == INT_MIN + 1);
    n[2].inline_css = "flex:2 3 20px;flex:initial";
    assert(!sb_style_document(&doc) && !n[2].style.flex && n[2].style.flex_shrink == SB_FLEX_ONE &&
           !n[2].style.flex_basis);
    n[2].inline_css = "flex:2 3 20px;flex:unset";
    assert(!sb_style_document(&doc) && !n[2].style.flex && n[2].style.flex_shrink == SB_FLEX_ONE &&
           !n[2].style.flex_basis);
    n[1].inline_css = "flex:2 3 12.50%";
    n[2].inline_css = "flex:inherit";
    assert(!sb_style_document(&doc) && n[1].style.flex_basis == -2250 &&
           n[2].style.flex == 2 * SB_FLEX_ONE && n[2].style.flex_shrink == 3 * SB_FLEX_ONE && n[2].style.flex_basis == -2250);
    n[2].inline_css = "flex-basis:+.01%";
    assert(!sb_style_document(&doc) && n[2].style.flex_basis == -1001);
    n[2].inline_css = "flex:1 0 999.99%";
    assert(!sb_style_document(&doc) && n[2].style.flex_basis == -100999);
    n[2].inline_css = "flex-basis:1000.00%";
    assert(!sb_style_document(&doc) && n[2].style.flex_basis == -1000);
    n[2].inline_css = "flex-basis:3%;flex-basis:-0.00%";
    assert(!sb_style_document(&doc) && n[2].style.flex_basis == INT_MIN + 1);
    n[2].inline_css = "flex:0 0 0";
    assert(!sb_style_document(&doc) && n[2].style.flex_basis == INT_MIN);
    n[2].inline_css = "flex-basis:-0.00px";
    assert(!sb_style_document(&doc) && n[2].style.flex_basis == INT_MIN);
    n[2].inline_css = "flex-basis:-0";
    assert(!sb_style_document(&doc) && n[2].style.flex_basis == INT_MIN);
    n[2].inline_css = "flex:1";
    assert(!sb_style_document(&doc) && n[2].style.flex_basis == INT_MIN + 1);
    n[2].inline_css = "flex:2 3 12.5%;flex:4 5 12.501% !important;flex:4 5 -0.01% !important;"
                      "flex:4 5 1000.01% !important;flex-basis:1%junk !important;"
                      "flex-basis:1%% !important;flex-basis:--1% !important;flex-basis:-0.1px !important";
    assert(!sb_style_document(&doc) && n[2].style.flex == 2 * SB_FLEX_ONE && n[2].style.flex_shrink == 3 * SB_FLEX_ONE &&
           n[2].style.flex_basis == -2250);
    n[2].inline_css = "flex-basis:12.5% !important;flex:3 4 33.25%";
    assert(!sb_style_document(&doc) && n[2].style.flex == 3 * SB_FLEX_ONE && n[2].style.flex_shrink == 4 * SB_FLEX_ONE &&
           n[2].style.flex_basis == -2250);
    n[2].inline_css = "";
    n[4].text = "span{flex-basis:12.5% !important}"
                "@media (min-width:400px){span{flex:2 3 33.25% !important}}";
    assert(!sb_style_for_viewport(&doc, 399, 100) && n[2].style.flex_basis == -2250);
    assert(!sb_style_for_viewport(&doc, 400, 100) && n[2].style.flex == 2 * SB_FLEX_ONE &&
           n[2].style.flex_shrink == 3 * SB_FLEX_ONE && n[2].style.flex_basis == -4325);
    sb_release(&doc.arena);
}

int main(void) {
    sb_view view = {0};
    sb_document doc = {0};
    sb_node n[9];
    view.limits.rules = 100;
    view.limits.memory_bytes = 1024 * 1024;
    structural_selectors(&view);
    sibling_selectors(&view);
    sibling_selector_limit(&view);
    attribute_selectors(&view);
    whitespace_modes(&view);
    decoration_modes(&view);
    paragraph_alignment(&view);
    justify_content(&view);
    gradient_styles(&view);
    item_alignment(&view);
    float_styles(&view);
    minimum_sizes(&view);
    order_values(&view);
    z_index_values(&view);
    fractional_widths(&view);
    percentage_heights(&view);
    inset_values(&view);
    fractional_flex_factors(&view);
    flex_components(&view);
    doc.arena.view = &view;
    doc.nodes = n;
    doc.count = 9;
    node(&n[0], "html", 0);
    node(&n[1], "head", 0);
    node(&n[2], "style", 1);
    node(&n[3], NULL, 2);
    node(&n[4], "body", 0);
    node(&n[5], "p", 4);
    node(&n[6], NULL, 5);
    node(&n[7], "script", 4);
    node(&n[8], "span", 5);
    n[2].first = 3;
    n[3].text = "p { color:#112233; padding:-1px; font-size:20px; }"
                ".red {color:#abcdef !important; padding: 5px; }"
                "#thing {color:#123456; padding: 1.5px; background-color:#123; "
                "display:block}"
                "p:hover {color:#000000 !important} p:not-supported {padding:99px}"
                "p {bad: 'x;y'; padding: 7px; color:bogus; }"
                "script {display:block} head {display:block}"
                "span {color:#010203; display:none} span {display:inline}";
    n[5].id = "thing";
    n[5].classes = "other red";
    n[5].inline_css = "color:#fedcba; padding:9px; font-size:7px; background-color:#aabbcc";
    assert(sb_style_document(&doc) == 0);
    assert(n[0].style.display == SB_BLOCK && n[1].style.display == SB_NONE);
    assert(n[5].style.color == 0xabcdef && n[5].style.padding[0] == 9);
    assert(n[5].style.font_size == 20 && n[5].style.background == 0xaabbcc &&
           n[5].style.has_background);
    assert(n[6].style.color == 0xabcdef && n[6].style.font_size == 20);
    assert(n[7].style.display == SB_NONE);
    assert(n[8].style.color == 0x010203 && n[8].style.display == SB_INLINE);
    n[5].inline_css = "color:#fedcba !important";
    assert(sb_style_document(&doc) == 0 && n[5].style.color == 0xfedcba);
    /* These checks stand alone from inline styles and distinguish specificity,
     * source order, invalid declarations and unsupported rule syntax. */
    n[5].inline_css = "";
    n[3].text = "#thing {color:#112233}"
                ".red {color:#445566; padding:4px}"
                "p {color:#778899; padding:2px}"
                "p {background-color:#000001}"
                "p {background-color:#000002}"
                "p {unknown:'a; } : { b'; padding:bogus; font-size:20px}"
                "p:hover {color:#ffffff !important; padding:99px !important}"
                "body + p {color:#ffffff !important; padding:99px !important}"
                "@unknown test;"
                "@unknown { p { color:#ffffff !important; padding:99px !important } }";
    assert(sb_style_document(&doc) == 0);
    assert(n[5].style.color == 0x112233);
    assert(n[5].style.padding[0] == 4);
    assert(n[5].style.background == 0x000002 && n[5].style.has_background);
    assert(n[5].style.font_size == 20);
    assert(n[8].style.color == 0x112233 && n[8].style.padding[0] == 0);

    /* Padding shorthands expand in top/right/bottom/left order. */
    n[3].text = "";
    const char *padding_forms[] = {"padding:1px", "padding:1px 2px",
                                   "padding:1px 2px 3px", "padding:1px 2px 3px 4px"};
    const int padding_expected[][4] = {{1, 1, 1, 1}, {1, 2, 1, 2},
                                       {1, 2, 3, 2}, {1, 2, 3, 4}};
    for (int i = 0; i < 4; ++i) {
        n[5].inline_css = padding_forms[i];
        assert(sb_style_document(&doc) == 0);
        for (int side = 0; side < 4; ++side)
            assert(n[5].style.padding[side] == padding_expected[i][side]);
    }
    n[3].text = "#thing {padding:1px 2px 3px 4px; padding-right:9px !important}"
                "p {padding:8px !important; padding-bottom:7px !important}";
    n[5].inline_css = "padding-left:6px !important; padding-top:5px;"
                      "padding:10px 11px 12px 13px; padding-bottom:0 !important";
    assert(sb_style_document(&doc) == 0);
    assert(n[5].style.padding[0] == 8 && n[5].style.padding[1] == 9 &&
           n[5].style.padding[2] == 0 && n[5].style.padding[3] == 6);
    n[3].text = "";
    n[5].inline_css = "padding:1px 2px 3px 4px; padding-top:5px; padding-right:6px;"
                      "padding-bottom:7px; padding-left:8px;"
                      "padding:10px -1px 12px 13px !important; padding:1px auto !important;"
                      "padding:1px 2px 3px 4px 5px !important; padding:1px bogus !important;"
                      "padding-top:-1px !important; padding-right:auto !important;"
                      "padding-bottom:1..5px !important; padding-left:2 !important";
    assert(sb_style_document(&doc) == 0);
    assert(n[5].style.padding[0] == 5 && n[5].style.padding[1] == 6 &&
           n[5].style.padding[2] == 7 && n[5].style.padding[3] == 8);
    n[5].inline_css = "padding-bottom:1.5px; padding-bottom:1..5px";
    assert(sb_style_document(&doc) == 0 && n[5].style.padding[2] == 2);
    n[5].inline_css = "padding:4px !important; padding-left:3px;"
                      "padding-right:0 !important; padding:2px !important";
    assert(sb_style_document(&doc) == 0);
    for (int side = 0; side < 4; ++side)
        assert(n[5].style.padding[side] == 2);
    n[5].inline_css = "padding:0% 10% 100% 1000%; padding-top:-1%; padding-left:1001%";
    assert(sb_style_document(&doc) == 0);
    assert(n[5].style.padding[0] == INT_MIN && n[5].style.padding[1] == -10 &&
           n[5].style.padding[2] == -100 && n[5].style.padding[3] == -1000);
    n[5].inline_css = "";

    n[0].inline_css = "font-size:20px";
    n[3].text = "@media (max-width:400px) {p {font-size:10px}}";
    n[5].inline_css = "width:2em; height:1rem; max-width:0em; max-height:0rem;"
                      "padding:1em 2rem; padding-left:3em; margin:1rem auto;"
                      "margin-top:2em; font-size:12px";
    assert(sb_style_for_viewport(&doc, 600, 100) == 0);
    assert(n[5].style.width == 24 && n[5].style.height == 20 &&
           n[5].style.max_width == INT_MIN && n[5].style.max_height == INT_MIN);
    assert(n[5].style.padding[0] == 12 && n[5].style.padding[1] == 40 &&
           n[5].style.padding[2] == 12 && n[5].style.padding[3] == 36);
    assert(n[5].style.margin[0] == 24 && n[5].style.margin[1] == SB_MARGIN_AUTO &&
           n[5].style.margin[2] == 20 && n[5].style.margin[3] == SB_MARGIN_AUTO);
    /* Signed margins resolve against the computed font; inherit keeps the
     * parent's computed lengths, including auto, across differing fonts. */
    n[5].inline_css = "font-size:12px; margin:-1.5em auto +2rem -1px;"
                      "margin:-1px invalid !important; margin-left:-+2px !important;"
                      "margin-right:--2em !important; padding-left:-2px";
    n[8].inline_css = "font-size:20px; margin:inherit; margin-bottom:initial";
    assert(sb_style_for_viewport(&doc, 600, 100) == 0);
    assert(n[5].style.margin[0] == -18 && n[5].style.margin[1] == SB_MARGIN_AUTO &&
           n[5].style.margin[2] == 40 && n[5].style.margin[3] == -1 && !n[5].style.padding[3]);
    assert(n[8].style.margin[0] == -18 && n[8].style.margin[1] == SB_MARGIN_AUTO &&
           !n[8].style.margin[2] && n[8].style.margin[3] == -1);
    n[8].inline_css = "margin:inherit 1px; margin-top:unset";
    assert(sb_style_for_viewport(&doc, 600, 100) == 0 && !n[8].style.margin[0] &&
           !n[8].style.margin[1]);
    n[8].inline_css = "";
    /* Percentages, including zero, retain their type through inheritance. */
    n[5].inline_css = "margin:-20% 0% +1000% -1px; font-size:12px;"
                      "gap:2em 5%; row-gap:-1%; gap:2px -5% !important;"
                      "margin:1px 1001% !important";
    n[8].inline_css = "font-size:20px; margin:inherit; gap:inherit; margin-left:unset";
    assert(sb_style_for_viewport(&doc, 600, 100) == 0);
    assert(n[5].style.margin_percent == 7 && n[5].style.margin[0] == -20 &&
           n[5].style.margin[1] == 0 && n[5].style.margin[2] == 1000 &&
           n[5].style.margin[3] == -1);
    assert(n[8].style.margin_percent == 7 && n[8].style.margin[0] == -20 &&
           n[8].style.margin[1] == 0 && n[8].style.margin[2] == 1000 &&
           n[8].style.margin[3] == 0);
    assert(!n[5].style.row_gap_percent && n[5].style.row_gap == 24 &&
           n[5].style.gap_percent && n[5].style.gap == 5);
    assert(!n[8].style.row_gap_percent && n[8].style.row_gap == 24 &&
           n[8].style.gap_percent && n[8].style.gap == 5);
    n[5].inline_css = "gap:0% 1rem; row-gap:normal; column-gap:3% !important;"
                      "gap:inherit 2px !important; margin:-1000% +0% 4px auto";
    assert(sb_style_for_viewport(&doc, 600, 100) == 0);
    assert(!n[5].style.row_gap_percent && !n[5].style.row_gap &&
           n[5].style.gap_percent && n[5].style.gap == 3);
    assert(n[5].style.margin_percent == 3 && n[5].style.margin[0] == -1000 &&
           n[5].style.margin[1] == 0 && n[5].style.margin[2] == 4 &&
           n[5].style.margin[3] == SB_MARGIN_AUTO);
    n[5].inline_css = "gap:0%";
    assert(sb_style_for_viewport(&doc, 600, 100) == 0 && n[5].style.row_gap_percent &&
           n[5].style.gap_percent && !n[5].style.row_gap && !n[5].style.gap);
    n[8].inline_css = "";
    n[5].inline_css = "width:2em; width:auto; padding:1em; padding-left:2rem";
    assert(sb_style_for_viewport(&doc, 300, 100) == 0);
    assert(n[5].style.width == 0 && n[5].style.padding[0] == 10 &&
           n[5].style.padding[3] == 40);
    n[5].inline_css = "width:10ch; max-width:+1.25CH; font-size:16px; margin:3px;"
                      "font-size:2ch; margin:2ch; height:3ch; padding:4ch";
    assert(sb_style_for_viewport(&doc, 300, 100) == 0);
    assert(n[5].style.width == (SB_WIDTH_CH | 1000) &&
           n[5].style.max_width == (SB_WIDTH_CH | 125) && n[5].style.font_size == 16 &&
           n[5].style.margin[0] == 3 && n[5].style.height == 0 && n[5].style.padding[0] == 0);
    n[5].inline_css = "width:0ch; max-width:.001ch";
    assert(sb_style_for_viewport(&doc, 300, 100) == 0 && n[5].style.width == INT_MIN &&
           n[5].style.max_width == INT_MIN);
    n[5].inline_css = "width:999999999999999999ch; max-width:1.239ch";
    assert(sb_style_for_viewport(&doc, 300, 100) == 0 &&
           n[5].style.width == (SB_WIDTH_CH | 100000000) &&
           n[5].style.max_width == (SB_WIDTH_CH | 123));
    n[5].inline_css = "width:2ch; width:-1ch; width:1.ch; max-width:3ch; max-width:ch";
    assert(sb_style_for_viewport(&doc, 300, 100) == 0 &&
           n[5].style.width == (SB_WIDTH_CH | 200) && n[5].style.max_width == (SB_WIDTH_CH | 300));
    n[0].inline_css = "";
    n[5].inline_css = "";
    n[3].text = "";

    /* Link defaults are below author rules and apply even to an empty href. */
    n[3].text = "";
    n[8].tag = "a";
    n[8].href = "";
    assert(sb_style_document(&doc) == 0 && n[8].style.color == 0x1459aa);
    n[8].href = NULL;
    assert(sb_style_document(&doc) == 0 && n[8].style.color == n[5].style.color);
    n[8].href = "#target";
    n[3].text = "a { color:#123456 }";
    assert(sb_style_document(&doc) == 0 && n[8].style.color == 0x123456);
    n[8].inline_css = "color:#abcdef";
    assert(sb_style_document(&doc) == 0 && n[8].style.color == 0xabcdef);
    {
        sb_node ordered[8];
        sb_document sheets = {0};
        sheets.arena.view = &view;
        sheets.nodes = ordered;
        sheets.count = 8;
        node(&ordered[0], "html", 0);
        node(&ordered[1], "link", 0);
        node(&ordered[2], "style", 0);
        node(&ordered[3], NULL, 2);
        node(&ordered[4], "link", 0);
        node(&ordered[5], "link", 0);
        node(&ordered[6], "p", 0);
        node(&ordered[7], "meta", 0);
        ordered[1].sheet =
            "p {color:#111111; padding:3px} link {display:block} meta {display:block}";
        ordered[2].first = 3;
        ordered[3].text = "p {color:#222222; padding:4px}";
        ordered[4].sheet = "p {color:#333333}";
        assert(sb_style_document(&sheets) == 0);
        assert(ordered[6].style.color == 0x333333 && ordered[6].style.padding[0] == 4);
        assert(ordered[1].style.display == SB_NONE && ordered[7].style.display == SB_NONE);
        ordered[4].sheet = NULL;
        assert(sb_style_document(&sheets) == 0);
        assert(ordered[6].style.color == 0x222222);
        view.limits.rules = 2;
        assert(sb_style_document(&sheets) == -1);
        view.error = NULL;
        view.limits.rules = 100;
    }
    {
        sb_node nodes[11];
        sb_document complex = {0};
        complex.arena.view = &view;
        complex.nodes = nodes;
        complex.count = 11;
        node(&nodes[0], "html", 0);
        node(&nodes[1], "body", 0);
        node(&nodes[2], "div", 1);
        node(&nodes[3], "div", 2);
        node(&nodes[4], "p", 3);
        node(&nodes[5], NULL, 4);
        node(&nodes[6], "style", 1);
        node(&nodes[7], NULL, 6);
        node(&nodes[8], "pre", 1);
        node(&nodes[9], NULL, 8);
        node(&nodes[10], "h2", 1);
        nodes[2].classes = "outer";
        nodes[3].classes = "inner outer";
        nodes[4].id = "chosen";
        nodes[4].classes = "a b";
        nodes[6].first = 7;
        nodes[7].text =
            "* {color:#010101}"
            "p, h2 {padding:3px}"
            ".outer > .inner p.a.b {color:#112233}"
            "body .outer > .inner > p {color:#445566}"
            "#chosen {color:#778899}"
            "p.a {color:#ffffff}"
            "p:hover, h2 {padding:99px}"
            "body > > p {background-color:#ffffff}"
            "p {white-space:pre; width:80%; max-width:250px;"
            "margin:1px 2px 3px auto; margin-left:4px; margin-right:7px !important;"
            "margin:8px; box-sizing:border-box; border:2px solid #aabbcc}"
            "p {width:1001%; max-width:32768px; border:2px dashed #ffffff}"
            "h2 {width:0; max-width:0%; padding:0; margin:18px 0 5px; white-space:normal}";
        assert(sb_style_document(&complex) == 0);
        assert(nodes[4].style.color == 0x778899 && nodes[4].style.padding[0] == 3);
        assert(!nodes[4].style.has_background);
        assert(nodes[4].style.width == -80 && nodes[4].style.max_width == 250);
        assert(nodes[4].style.margin[0] == 8 && nodes[4].style.margin[1] == 7 &&
               nodes[4].style.margin[2] == 8 && nodes[4].style.margin[3] == 8);
        assert(nodes[4].style.border_box && nodes[4].style.border == 2 &&
               nodes[4].style.border_color == 0xaabbcc);
        assert(nodes[4].style.pre && nodes[5].style.pre && nodes[8].style.pre &&
               nodes[9].style.pre);
        assert(nodes[10].style.display == SB_BLOCK && nodes[10].style.font_size == 20);
        assert(nodes[10].style.padding[0] == 0 && nodes[10].style.width == INT_MIN &&
               nodes[10].style.max_width == INT_MIN && !nodes[10].style.pre &&
               nodes[10].style.margin[0] == 18 && nodes[10].style.margin[1] == 0 &&
               nodes[10].style.margin[2] == 5 && nodes[10].style.margin[3] == 0);
        nodes[4].inline_css =
            "margin:0 auto; white-space:normal; width:auto; max-width:none; border:0 solid #000000";
        assert(sb_style_document(&complex) == 0);
        assert(nodes[4].style.margin[0] == 0 && nodes[4].style.margin[1] == 7 &&
               nodes[4].style.margin[2] == 0 && nodes[4].style.margin[3] == SB_MARGIN_AUTO &&
               nodes[4].style.border == 0);
        assert(!nodes[4].style.pre && !nodes[5].style.pre && nodes[4].style.width == 0 &&
               nodes[4].style.max_width == 0);
        /* A descendant search must consider more than the nearest candidate. */
        nodes[7].text = "body > .outer p {color:#123456} .inner > p {padding:5px}";
        nodes[4].inline_css = "";
        assert(sb_style_document(&complex) == 0);
        assert(nodes[4].style.color == 0x123456 && nodes[4].style.padding[0] == 5);
        char long_selector[256] = {0};
        for (int part = 0; part < 33; ++part)
            strcat(long_selector, "p ");
        strcat(long_selector, "{color:#abcdef}");
        nodes[7].text = long_selector;
        assert(sb_style_document(&complex) == -1 && strstr(view.error, "complexity"));
        view.error = NULL;
    }
    {
        sb_node nodes[9];
        sb_document fonts = {0};
        fonts.arena.view = &view;
        fonts.nodes = nodes;
        fonts.count = 9;
        node(&nodes[0], "html", 0);
        node(&nodes[1], "body", 0);
        node(&nodes[2], "p", 1);
        node(&nodes[3], "span", 2);
        node(&nodes[4], NULL, 3);
        node(&nodes[5], "h1", 1);
        node(&nodes[6], "style", 0);
        node(&nodes[7], NULL, 6);
        node(&nodes[8], "p", 1);
        nodes[2].id = "chosen";
        nodes[6].first = 7;
        nodes[7].text = "html {font-size:1.5rem} body {font-size:125%}"
                        "p {font-size:2em} #chosen {font-size:.50em !important}"
                        "span {font-size:1.25rem} h1 {font-size:0.5em}";
        nodes[2].inline_css = "font-size:80px";
        assert(sb_style_document(&fonts) == 0);
        assert(nodes[0].style.font_size == 24 && nodes[1].style.font_size == 30);
        assert(nodes[2].style.font_size == 15 && nodes[8].style.font_size == 60);
        assert(nodes[3].style.font_size == 30 && nodes[4].style.font_size == 30);
        assert(nodes[5].style.font_size == 15);
        nodes[2].inline_css = "font-size:17px !important";
        assert(sb_style_document(&fonts) == 0 && nodes[2].style.font_size == 17);
        nodes[0].inline_css = "font-size:8px";
        nodes[1].inline_css = "font-size:96px";
        nodes[2].inline_css = "font-size:97px !important; font-size:7px !important;"
                              "font-size:16..0px !important; font-size:-1em !important;"
                              "font-size:1.em !important";
        nodes[3].inline_css = "font-size:0.01em";
        nodes[5].inline_css = "font-size:99999999999999999999%";
        assert(sb_style_document(&fonts) == 0);
        assert(nodes[0].style.font_size == 8 && nodes[1].style.font_size == 96);
        assert(nodes[2].style.font_size == 48 && nodes[3].style.font_size == 8);
        assert(nodes[5].style.font_size == 96);
        nodes[2].inline_css = "font-size:16.0px !important";
        assert(!sb_style_document(&fonts) && nodes[2].style.font_size == 16);
        nodes[2].inline_css = "font-size:16.5px !important; font-size:16..5px !important";
        assert(!sb_style_document(&fonts) && nodes[2].style.font_size == 17);
        nodes[0].inline_css = "font-size:150%";
        nodes[1].inline_css = "font-size:1.25em";
        nodes[2].inline_css = "font-size:12.5% !important";
        nodes[3].inline_css = "font-size:1.333em";
        assert(sb_style_document(&fonts) == 0);
        assert(nodes[0].style.font_size == 24 && nodes[1].style.font_size == 30);
        assert(nodes[2].style.font_size == 8 && nodes[3].style.font_size == 11);
    }
    {
        sb_node nodes[8];
        sb_document images = {0};
        images.arena.view = &view;
        images.nodes = nodes;
        images.count = 8;
        node(&nodes[0], "html", 0);
        node(&nodes[1], "body", 0);
        node(&nodes[2], "img", 1);
        node(&nodes[3], "img", 1);
        node(&nodes[4], "span", 2);
        node(&nodes[5], "style", 0);
        node(&nodes[6], NULL, 5);
        node(&nodes[7], "img", 1);
        nodes[2].hint_width = 180;
        nodes[2].hint_height = 75;
        nodes[3].hint_width = INT_MIN;
        nodes[3].hint_height = 40;
        nodes[7].hint_width = 11;
        nodes[7].hint_height = 12;
        nodes[5].first = 6;
        nodes[6].text = "";
        assert(sb_style_document(&images) == 0);
        assert(nodes[2].style.width == 180 && nodes[2].style.height == 75);
        assert(nodes[3].style.width == INT_MIN && nodes[3].style.height == 40);
        assert(!nodes[2].style.max_height && !nodes[2].style.clip_overflow &&
               nodes[2].style.object_fit == SB_FIT_FILL);
        nodes[2].classes = "card";
        nodes[6].text = "img {height:14px; max-height:30px; overflow:clip; object-fit:contain}"
                        ".card {height:20px !important; object-fit:cover}"
                        "img {height:25px; max-height:10%; overflow:visible; object-fit:scale-down}"
                        "img {height:-1px; max-height:32768px; height:1..5px; height:100%;"
                        "max-height:auto; overflow:scrollx; object-fit:bogus}";
        nodes[2].inline_css = "width:auto; height:auto; max-height:0; overflow:hidden";
        nodes[3].inline_css = "height:0px; max-height:none; object-fit:fill";
        assert(sb_style_document(&images) == 0);
        assert(nodes[2].style.width == 0 && nodes[2].style.height == 20 &&
               nodes[2].style.max_height == INT_MIN && nodes[2].style.clip_overflow &&
               nodes[2].style.object_fit == SB_FIT_COVER);
        assert(nodes[3].style.width == INT_MIN && nodes[3].style.height == INT_MIN &&
               nodes[3].style.max_height == 0 && !nodes[3].style.clip_overflow &&
               nodes[3].style.object_fit == SB_FIT_FILL);
        assert(nodes[7].style.height == -10001 && nodes[7].style.max_height == -1001 &&
               nodes[7].style.object_fit == SB_FIT_SCALE_DOWN);
        assert(nodes[4].style.height == 0 && nodes[4].style.max_height == 0 &&
               !nodes[4].style.clip_overflow && nodes[4].style.object_fit == SB_FIT_FILL);
        nodes[7].inline_css = "height:1.5px; height:1..5px";
        assert(!sb_style_document(&images) && nodes[7].style.height == 2);
        nodes[7].inline_css = "";
        nodes[2].inline_css = "height:auto !important; max-height:none; object-fit:fill !important";
        assert(sb_style_document(&images) == 0);
        assert(nodes[2].style.height == 0 && nodes[2].style.max_height == 0 &&
               nodes[2].style.object_fit == SB_FIT_FILL);
        nodes[6].text = "img {object-position:78% 50%}"
                        ".card {object-position:0% 100% !important}"
                        "img {object-position:100% 0%; object-position:1001% 50%;"
                        "object-position:-1001% 20%; object-position:50.001% 50%;"
                        "object-position:top 40%; object-position:left right}"
                        "span {object-position:50% 50% 50%}";
        nodes[2].inline_css = "object-position:45% 65%";
        nodes[3].inline_css = "object-position:78% 50%";
        assert(sb_style_document(&images) == 0);
        assert(nodes[2].style.object_x == -5000 && nodes[2].style.object_y == 5000);
        assert(nodes[3].style.object_x == 2800 && nodes[3].style.object_y == 0);
        assert(nodes[7].style.object_x == 5000 && nodes[7].style.object_y == -5000);
        assert(nodes[4].style.object_x == 0 && nodes[4].style.object_y == 0);
        nodes[2].inline_css = "object-position:center !important";
        nodes[3].inline_css = "object-position:center 100%";
        assert(sb_style_document(&images) == 0);
        assert(nodes[2].style.object_x == 0 && nodes[2].style.object_y == 0);
        assert(nodes[3].style.object_x == 0 && nodes[3].style.object_y == 5000);
    }
    {
        sb_node nodes[8];
        sb_document positioned = {0};
        positioned.arena.view = &view;
        positioned.nodes = nodes;
        positioned.count = 8;
        node(&nodes[0], "html", 0);
        node(&nodes[1], "div", 0);
        node(&nodes[2], "span", 1);
        node(&nodes[3], NULL, 2);
        node(&nodes[4], "span", 1);
        node(&nodes[5], "span", 1);
        node(&nodes[6], "style", 0);
        node(&nodes[7], NULL, 6);
        nodes[1].inline_css = "position:relative; top:7px; z-index:5";
        nodes[2].id = "selected";
        nodes[2].inline_css = "top:auto; right:+9px; bottom:0; left:-32767px; z-index:-32767";
        nodes[4].inline_css = "position:absolute; display:none";
        nodes[5].inline_css = "position:relative; display:inline; top:+0px; z-index:auto";
        nodes[6].first = 7;
        nodes[7].text = "#selected {position:absolute; top:-12px !important; right:-2px;"
                        "bottom:8px; left:1px; z-index:+32767}"
                        "span {position:relative; top:10px}"
                        "#selected {top:10%; right:-32768px; bottom:2.5px; left:+;"
                        "z-index:32768; z-index:1.5; position:fixed}";
        assert(sb_style_document(&positioned) == 0);
        assert(nodes[1].style.position == SB_RELATIVE && nodes[1].style.inset[0] == 7 &&
               nodes[1].style.z_index_set && nodes[1].style.z_index == 5);
        assert(nodes[2].style.position == SB_ABSOLUTE && nodes[2].style.display == SB_BLOCK);
        assert(nodes[2].style.inset_mask == 15 && nodes[2].style.inset[0] == -12 &&
               nodes[2].style.inset[1] == 9 && nodes[2].style.inset[2] == 0 &&
               nodes[2].style.inset[3] == -32767 && nodes[2].style.z_index == -32767 &&
               nodes[2].style.z_index_set);
        assert(nodes[3].style.position == SB_STATIC && !nodes[3].style.inset_mask &&
               nodes[3].style.z_index == 0);
        assert(nodes[4].style.position == SB_ABSOLUTE && nodes[4].style.display == SB_NONE);
        assert(nodes[5].style.position == SB_RELATIVE && nodes[5].style.display == SB_INLINE &&
               nodes[5].style.inset_mask == 1 && nodes[5].style.inset[0] == 0 &&
               nodes[5].style.z_index == 0 && !nodes[5].style.z_index_set);
        nodes[2].inline_css = "position:static; top:auto !important; right:auto; bottom:auto;"
                              "left:auto; z-index:auto";
        assert(sb_style_document(&positioned) == 0);
        assert(nodes[2].style.position == SB_STATIC && nodes[2].style.display == SB_INLINE &&
               !nodes[2].style.inset_mask && nodes[2].style.z_index == 0 && !nodes[2].style.z_index_set);
        nodes[1].inline_css = "z-index:0; z-index:1.5; z-index:32768";
        assert(!sb_style_document(&positioned) && nodes[1].style.z_index_set && nodes[1].style.z_index == 32768);
        nodes[1].inline_css = "z-index:0; z-index:auto";
        assert(!sb_style_document(&positioned) && !nodes[1].style.z_index_set && !nodes[1].style.z_index);
        nodes[1].inline_css = "z-index:0 !important; z-index:auto";
        assert(!sb_style_document(&positioned) && nodes[1].style.z_index_set && !nodes[1].style.z_index);
        nodes[1].inline_css = "z-index:auto !important; z-index:-1";
        assert(!sb_style_document(&positioned) && !nodes[1].style.z_index_set && !nodes[1].style.z_index);
        nodes[0].inline_css = "font-size:20px";
        nodes[1].inline_css = "position:relative;top:1.5em;right:-.5rem;bottom:0em;left:21em;"
                              "font-size:12px;top:-+2em;right:++1rem;left:1001%;color:pink;background:lightblue";
        assert(sb_style_document(&positioned) == 0 && nodes[1].style.inset_mask == 15 &&
               nodes[1].style.inset[0] == 18 && nodes[1].style.inset[1] == -10 &&
               nodes[1].style.inset[2] == 0 && nodes[1].style.inset[3] == 252 &&
               nodes[1].style.color == 0xffc0cb && nodes[1].style.background == 0xadd8e6);
        nodes[1].inline_css = "color:lightgreen;background:lightgray";
        assert(!sb_style_document(&positioned) && nodes[1].style.color == 0x90ee90 &&
               nodes[1].style.background == 0xd3d3d3);
        nodes[1].inline_css = "left:-1.25em;left:auto;right:+.5em;top:-0.5em;"
                              "bottom:2rem;font-size:20px";
        assert(sb_style_document(&positioned) == 0 && nodes[1].style.inset_mask == 7 &&
               nodes[1].style.inset[0] == -10 && nodes[1].style.inset[1] == 10 &&
               nodes[1].style.inset[2] == 40 && nodes[1].style.inset[3] == 0);
    }
    {
        sb_node nodes[7];
        sb_document media = {0};
        media.arena.view = &view;
        media.nodes = nodes;
        media.count = 7;
        node(&nodes[0], "html", 0);
        node(&nodes[1], "link", 0);
        node(&nodes[2], "style", 0);
        node(&nodes[3], NULL, 2);
        node(&nodes[4], "link", 0);
        node(&nodes[5], "p", 0);
        node(&nodes[6], NULL, 5);
        nodes[1].sheet = "p {color:#111111} @media (max-width:600px) {p {color:#aa0000}}";
        nodes[2].first = 3;
        nodes[3].text = "@media screen and (min-width:600px) and (max-width:600px)"
                        " {p {color:#00aa00}}"
                        "@media (width:600px) {p {padding:4px}}"
                        "@media all and (max-width:800px) {"
                        " @media (min-width:600px) {p {background-color:#aabbcc}} }"
                        "@media screen and(max-width:600px) {p {color:#ffffff !important}}"
                        "@media (min-width:1px) and(max-width:600px) {p {padding:99px !important}}"
                        "@media print {p {color:#ffffff !important}}"
                        "@media (min-height:1px), (min-width: nope) {p {color:#ffffff !important}}";
        nodes[4].sheet = "@media print, screen and (min-width:601px) {p {color:#0000aa}}"
                         "@media all {p {font-size:20px}} p {font-size:16px}";
        assert(sb_style_for_viewport(&media, 0, 100) == 0 && media.has_media);
        assert(nodes[5].style.color == 0x111111 && nodes[5].style.padding[0] == 0 &&
               !nodes[5].style.has_background && nodes[5].style.font_size == 16);
        assert(sb_style_for_viewport(&media, 600, 100) == 0);
        assert(nodes[5].style.color == 0x00aa00 && nodes[5].style.padding[0] == 4 &&
               nodes[5].style.has_background && nodes[5].style.background == 0xaabbcc &&
               nodes[5].style.font_size == 16 && nodes[6].style.color == 0x00aa00);
        assert(sb_style_for_viewport(&media, 601, 100) == 0);
        assert(nodes[5].style.color == 0x0000aa && nodes[5].style.padding[0] == 0);
        assert(sb_style_for_viewport(&media, 749, 125) == 0 && nodes[5].style.color == 0xaa0000);
        assert(sb_style_for_viewport(&media, 750, 125) == 0 && nodes[5].style.color == 0x00aa00);
        assert(sb_style_for_viewport(&media, 751, 125) == 0 && nodes[5].style.color == 0x111111);
        assert(sb_style_for_viewport(&media, 752, 125) == 0 && nodes[5].style.color == 0x0000aa);
        nodes[1].sheet = "@media SCREEN and (MAX-WIDTH:600PX), (width:900px) {p {color:#123456}}";
        nodes[3].text = "@media all { p {padding:6px} }";
        nodes[4].sheet = "";
        assert(sb_style_for_viewport(&media, 900, 100) == 0 && nodes[5].style.color == 0x123456 &&
               nodes[5].style.padding[0] == 6);
        nodes[1].sheet = "@media (min-width:999px) {p {color:#ffffff}} p {color:#123456}";
        nodes[3].text = "";
        view.limits.rules = 1;
        assert(sb_style_for_viewport(&media, 200, 100) == -1 && view.error);
        view.error = NULL;
        view.limits.rules = 100;
        char nested[1024] = {0};
        for (int i = 0; i < 17; ++i)
            strcat(nested, "@media all{");
        strcat(nested, "p{color:#123456}");
        for (int i = 0; i < 17; ++i)
            strcat(nested, "}");
        nodes[1].sheet = nested;
        assert(sb_style_for_viewport(&media, 0, 100) == -1 && strstr(view.error, "depth"));
        view.error = NULL;
    }
    {
        sb_node nodes[9];
        sb_document flexdoc = {0};
        flexdoc.arena.view = &view;
        flexdoc.nodes = nodes;
        flexdoc.count = 9;
        node(&nodes[0], "html", 0);
        node(&nodes[1], "div", 0);
        node(&nodes[2], "a", 1);
        node(&nodes[3], "span", 1);
        node(&nodes[4], "img", 1);
        node(&nodes[5], NULL, 1);
        node(&nodes[6], "span", 2);
        node(&nodes[7], "style", 0);
        node(&nodes[8], NULL, 7);
        nodes[1].classes = "row";
        nodes[2].id = "anchor";
        nodes[2].href = "#item";
        nodes[3].classes = "hidden";
        nodes[7].first = 8;
        nodes[8].text = ".row {display:flex; gap:12px; column-gap:8px !important; gap:4px}"
                        "#anchor {display:inline; flex:2}"
                        ".hidden {display:none; flex:3}"
                        "img {flex:none}"
                        "@media (max-width:600px) {.row {display:block}}";
        assert(sb_style_for_viewport(&flexdoc, 800, 100) == 0);
        assert(nodes[1].style.display == SB_BLOCK && nodes[1].style.flex_row &&
               nodes[1].style.gap == 8);
        assert(nodes[2].style.display == SB_BLOCK && nodes[2].style.flex == 2 * SB_FLEX_ONE);
        assert(nodes[3].style.display == SB_NONE && nodes[3].style.flex == 3 * SB_FLEX_ONE);
        assert(nodes[4].style.display == SB_BLOCK && nodes[4].style.flex == 0);
        assert(nodes[5].style.display == SB_INLINE && nodes[6].style.display == SB_INLINE);
        assert(sb_style_for_viewport(&flexdoc, 600, 100) == 0);
        assert(nodes[1].style.display == SB_BLOCK && !nodes[1].style.flex_row);
        assert(nodes[2].style.display == SB_INLINE && nodes[4].style.display == SB_INLINE);
        nodes[1].inline_css = "display:flex; column-gap:0 !important; gap:22px;"
                              "gap:1..5px !important; column-gap:-1px !important; gap:10px 20px";
        nodes[2].inline_css = "flex:+7; flex:0; flex:-2; flex:1.5; flex:32768; flex:2 1 auto";
        assert(sb_style_for_viewport(&flexdoc, 600, 100) == 0);
        assert(nodes[1].style.flex_row && nodes[1].style.gap == 0);
        assert(nodes[2].style.display == SB_BLOCK && nodes[2].style.flex == 2 * SB_FLEX_ONE &&
               nodes[2].style.flex_shrink == SB_FLEX_ONE && !nodes[2].style.flex_basis);
        nodes[1].inline_css = "display:flex; gap:1.5px !important; gap:1..5px !important";
        assert(!sb_style_for_viewport(&flexdoc, 600, 100) &&
               nodes[1].style.gap == SB_GAP_FRACTION + 3 * SB_GAP_SCALE / 2 &&
               nodes[1].style.row_gap == SB_GAP_FRACTION + 3 * SB_GAP_SCALE / 2);
        nodes[1].inline_css = "display:none; display:flex !important; display:block";
        nodes[2].inline_css = "flex:none !important; flex:5";
        assert(sb_style_for_viewport(&flexdoc, 800, 100) == 0);
        assert(nodes[1].style.flex_row && nodes[2].style.flex == 0);
        nodes[1].inline_css = "display:inline !important";
        assert(sb_style_for_viewport(&flexdoc, 800, 100) == 0);
        assert(!nodes[1].style.flex_row && nodes[1].style.display == SB_INLINE &&
               nodes[2].style.display == SB_INLINE);
        nodes[2].inline_css = "flex:1 0 auto; flex:2 1 auto; flex:3 0 0;"
                              "flex:0 0 auto; flex:-1 0 auto; flex:2 0 auto extra;"
                              "flex:2 0px auto; flex:32768 0 auto";
        assert(sb_style_for_viewport(&flexdoc, 800, 100) == 0);
        assert(nodes[2].style.flex == 0 && nodes[2].style.flex_shrink == 0 && !nodes[2].style.flex_basis);
        nodes[2].inline_css = "flex:1 0 auto; flex:3";
        assert(sb_style_for_viewport(&flexdoc, 800, 100) == 0);
        assert(nodes[2].style.flex == 3 * SB_FLEX_ONE && nodes[2].style.flex_shrink == SB_FLEX_ONE &&
               nodes[2].style.flex_basis == INT_MIN + 1);
        nodes[2].inline_css = "flex:2; flex:4 0 AUTO";
        assert(sb_style_for_viewport(&flexdoc, 800, 100) == 0);
        assert(nodes[2].style.flex == 4 * SB_FLEX_ONE && nodes[2].style.flex_shrink == 0 && !nodes[2].style.flex_basis);
        nodes[2].inline_css = "flex:4 0 auto; flex:none";
        assert(sb_style_for_viewport(&flexdoc, 800, 100) == 0);
        assert(nodes[2].style.flex == 0 && nodes[2].style.flex_shrink == 0 && !nodes[2].style.flex_basis);
        nodes[2].inline_css = "flex:5 0 auto !important; flex:none; flex:2";
        assert(sb_style_for_viewport(&flexdoc, 800, 100) == 0);
        assert(nodes[2].style.flex == 5 * SB_FLEX_ONE && nodes[2].style.flex_shrink == 0 && !nodes[2].style.flex_basis);
        nodes[2].inline_css = "flex:5 0 auto; flex:none !important";
        assert(sb_style_for_viewport(&flexdoc, 800, 100) == 0);
        assert(nodes[2].style.flex == 0 && nodes[2].style.flex_shrink == 0 && !nodes[2].style.flex_basis);
    }
    {
        static const struct {
            const char *name;
            uint32_t rgb;
        } colors[] = {{"black", 0x000000},  {"silver", 0xc0c0c0},  {"gray", 0x808080},
                      {"white", 0xffffff},  {"maroon", 0x800000},  {"red", 0xff0000},
                      {"purple", 0x800080}, {"fuchsia", 0xff00ff}, {"green", 0x008000},
                      {"lime", 0x00ff00},   {"olive", 0x808000},   {"yellow", 0xffff00},
                      {"navy", 0x000080},   {"blue", 0x0000ff},    {"teal", 0x008080},
                      {"aqua", 0x00ffff},   {"orange", 0xffa500}};
        sb_node nodes[5];
        sb_document palette = {0};
        palette.arena.view = &view;
        palette.nodes = nodes;
        palette.count = 5;
        node(&nodes[0], "html", 0);
        node(&nodes[1], "p", 0);
        node(&nodes[2], "style", 0);
        node(&nodes[3], NULL, 2);
        node(&nodes[4], NULL, 1);
        nodes[2].first = 3;
        nodes[3].text = "p {background:red; background-color:blue !important;"
                        "background:green; border:2px solid OrAnGe}"
                        "p {background: red url(x); color: bogus; border:1px solid bogus}";
        nodes[1].inline_css = "background: red";
        assert(sb_style_document(&palette) == 0);
        assert(nodes[1].style.has_background && nodes[1].style.background == 0x0000ff);
        assert(nodes[1].style.border == 2 && nodes[1].style.border_color == 0xffa500);
        nodes[1].inline_css = "border-color: GrEeN; background: blue !important";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.border_color == 0x008000);
        nodes[1].inline_css = "color: GrEeN; background:orange !important";
        assert(sb_style_document(&palette) == 0);
        assert(nodes[1].style.color == 0x008000 && nodes[4].style.color == 0x008000);
        assert(nodes[1].style.background == 0xffa500);
        nodes[1].inline_css = "background-color: red !important; background: blue !important;"
                              "background: green red !important";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.background == 0x0000ff);
        nodes[1].inline_css = "color:#aBc; background:#Fd9; border:2px solid #000";
        assert(sb_style_document(&palette) == 0);
        assert(nodes[1].style.color == 0xaabbcc && nodes[1].style.background == 0x0000ff &&
               nodes[1].style.border == 2 && nodes[1].style.border_color == 0);
        nodes[1].inline_css = "color:#aBc; color:#12; color:#1234; color:#12g;"
                              "color:#12345678; color:#12345z;"
                              "border:3px solid #fD9; border:9px solid #12g;"
                              "border:8px solid #abcg";
        assert(sb_style_document(&palette) == 0);
        assert(nodes[1].style.color == 0xaabbcc && nodes[1].style.border == 3 &&
               nodes[1].style.border_color == 0xffdd99);
        nodes[1].inline_css = "color:rgb(255, 0, 128); border:2px solid rgb(100% 0% 50%);"
                              "color:rgb(1, 2 3); color:rgb(1 2 3 / .5);";
        assert(sb_style_document(&palette) == 0);
        assert(nodes[1].style.color == 0xff0080 && nodes[1].style.border == 2 &&
               nodes[1].style.border_color == 0xff0080);
        nodes[1].inline_css = "color:rgb(-2 +300 50%); color:rgb(1.5 2 3 / .5);"
                              "color:rgb(1%, 2, 3%);";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.color == 0x00ff80);
        const struct { const char *value; unsigned expected; } opaque[] = {
            {"rgb(0 128.0 0)", 0x008000}, {"rgb(0% 50% 0% / 1.0)", 0x008000},
            {"rgba(0, 128.0, 0, 100%)", 0x008000}, {"rgba(0 128 0 / 2)", 0x008000},
            {"#070F", 0x007700}, {"#008000FF", 0x008000},
            {"rgb(none 1.28e2 none)", 0x008000},
            {"rgba(1e2%,5E+1%,.5e2%,10e-1)", 0xff8080},
            {"rgb(1e9999999999 1e-9999999999 0e999999)", 0xff0000},
            {"rgb(1.5 .5 0)", 0x020100},
            {"rgb(0.1960784% 0 0)", 0x000000},
            {"rgb(0.1960785% 0 0)", 0x010000},
            {"rgb(999999999999999999999 -999999999999999999999 0)", 0xff0000},
            {"rgba(0 0 0 / 999999999999999999999)", 0x000000}
        };
        for (size_t i = 0; i < sizeof opaque / sizeof opaque[0]; ++i) {
            char declaration[128];
            snprintf(declaration, sizeof declaration, "color:%s", opaque[i].value);
            nodes[1].inline_css = declaration;
            assert(sb_style_document(&palette) == 0 && nodes[1].style.color == opaque[i].expected);
        }
        nodes[1].inline_css = "color:#123; color:#070e; color:#008000fe;"
                              "color:rgb(1 2 3 / 99%); color:rgba(1,2,3,.9);"
                              "color:rgb(1 2 3 / 0.9999999999999999);"
                              "color:rgb(none,1,2); color:rgba(1,2,3,none);"
                              "color:rgb(1e- 2 3); color:rgb(1 2 3 / 1e);"
                              "color:rgb(1.,2,3); color:rgb(1,2,3 / 1);";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.color == 0x112233);
        nodes[3].text = "";
        const struct { const char *value; unsigned rgb, transparency; } backgrounds[] = {
            {"#1234", 0x112233, 187}, {"#12345680", 0x123456, 127},
            {"#abcd", 0xaabbcc, 34}, {"rgb(10 20 30 / .5)", 0x0a141e, 127},
            {"rgba(10, 20, 30, 25%)", 0x0a141e, 191},
            {"rgb(10 20 30 / -20%)", 0x0a141e, 255},
            {"rgba(10,20,30,2)", 0x0a141e, 0},
            {"rgb(10 20 30 / 0.001)", 0x0a141e, 255},
            {"rgb(none 12 24 / none)", 0x000c18, 255},
            {"hsl(240 100% 50% / 5e-1)", 0x0000ff, 127},
            {"transparent", 0, 255}, {"red", 0xff0000, 0}
        };
        for (size_t i = 0; i < sizeof backgrounds / sizeof backgrounds[0]; ++i) {
            char declaration[128];
            snprintf(declaration, sizeof declaration, "background-color:%s", backgrounds[i].value);
            nodes[1].inline_css = declaration;
            assert(sb_style_document(&palette) == 0);
            assert(nodes[1].style.background == backgrounds[i].rgb &&
                   nodes[1].style.background_transparency == backgrounds[i].transparency &&
                   nodes[1].style.has_background == (backgrounds[i].transparency != 255));
        }
        nodes[1].inline_css = "background:red; background:transparent;"
                              "background:#12345z; background:rgb(1 2 3 / nope)";
        assert(sb_style_document(&palette) == 0 && !nodes[1].style.has_background &&
               nodes[1].style.background_transparency == 255);
        const struct { const char *color; unsigned rgb, transparency; } borders[] = {
            {"#abcd", 0xaabbcc, 34}, {"#12345680", 0x123456, 127},
            {"hwb(120 0% 0% / 25%)", 0x00ff00, 191},
            {"RebeccaPurple", 0x663399, 0},
            {"#ffffff00", 0xffffff, 255}, {"transparent", 0, 255},
            {"rgba(10, 20, 30, 25%)", 0x0a141e, 191},
            {"rgb(1 2 3 / -2)", 0x010203, 255}, {"rgb(1 2 3 / 2)", 0x010203, 0}
        };
        for (size_t i = 0; i < sizeof borders / sizeof borders[0]; ++i) {
            char declaration[128];
            snprintf(declaration, sizeof declaration, "border:2px solid %s", borders[i].color);
            nodes[1].inline_css = declaration;
            assert(sb_style_document(&palette) == 0);
            assert(nodes[1].style.border == 2 && nodes[1].style.border_color == borders[i].rgb &&
                   nodes[1].style.border_transparency == borders[i].transparency);
        }
        nodes[1].inline_css = "border:2px solid #ffffff00; border:3px solid #abcg";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.border == 2 &&
               nodes[1].style.border_color == 0xffffff && nodes[1].style.border_transparency == 255);
        nodes[1].inline_css = "border:2px solid red; border-color:rgba(1,2,3,.5);"
                              "border:3px solid rgb(1 2 / 3)";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.border == 2 &&
               nodes[1].style.border_color == 0x010203 && nodes[1].style.border_transparency == 127);
        nodes[1].inline_css = "color:blue; background:currentColor; border:2px solid; color:red";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.color == 0xff0000 &&
               nodes[1].style.background == 0xff0000 && nodes[1].style.has_background &&
               nodes[1].style.border_color == 0xff0000 && !nodes[1].style.border_transparency);
        nodes[1].inline_css = "border:1px solid #0008; border:2px solid currentColor;"
                              "border-color:blue !important; color:red";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.border == 2 &&
               nodes[1].style.border_color == 0x0000ff && !nodes[1].style.border_transparency);
        nodes[1].inline_css = "border:2px solid red; border-width:5px; border-style:hidden;"
                              "border-style:solid; border-color:transparent";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.border == 5 &&
               nodes[1].style.border_transparency == 255);
        nodes[1].inline_css = "border:2px solid red; border-style:none";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.border == 0);
        nodes[1].inline_css = "border-width:8px !important; border-style:solid !important;"
                              "border:none; border-color:blue";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.border == 8 &&
               nodes[1].style.border_color == 0x0000ff);
        nodes[1].inline_css = "color:blue; border:8px solid red; border:none; border-style:solid";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.border == 3 &&
               nodes[1].style.border_color == 0x0000ff);
        nodes[1].inline_css = "border:solid; border-width:thick";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.border == 5);
        nodes[1].inline_css = "border:0; border-style:solid";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.border == 0);
        nodes[1].inline_css = "border:2px solid red; border:5px dashed blue;"
                              "border-width:2px 3px; border-style:solid none";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.border == 2 &&
               nodes[1].style.border_color == 0xff0000);
        nodes[0].inline_css = "color:#123456; background:currentColor";
        nodes[1].inline_css = "color:currentColor; background:inherit; border:2px solid";
        node(&nodes[4], "span", 1);
        nodes[4].inline_css = "color:blue; background:inherit";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.color == 0x123456 &&
               nodes[1].style.border_color == 0x123456 && nodes[1].style.background == 0x123456 &&
               nodes[4].style.background == 0x0000ff && nodes[4].style.background_current);
        nodes[0].inline_css = "background:#12345680";
        nodes[1].inline_css = "background:inherit";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.has_background &&
               nodes[1].style.background == 0x123456 && nodes[1].style.background_transparency == 127);
        nodes[0].inline_css = "background:transparent";
        assert(sb_style_document(&palette) == 0 && !nodes[1].style.has_background &&
               nodes[1].style.background_transparency == 255);
        nodes[0].inline_css = "background:#1238; background-clip:content-box";
        nodes[1].inline_css = "background:inherit";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.background_clip == SB_BACKGROUND_CONTENT &&
               nodes[1].style.background == 0x112233 && nodes[1].style.background_transparency == 119);
        nodes[1].inline_css = "background-clip:inherit; background-color:red";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.background_clip == SB_BACKGROUND_CONTENT &&
               nodes[1].style.background == 0xff0000);
        nodes[1].inline_css = "background-clip:padding-box; background:red";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.background_clip == SB_BACKGROUND_BORDER);
        nodes[1].inline_css = "background-clip:padding-box !important; background:blue;"
                              "background-clip:invalid; background:red url(x)";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.background_clip == SB_BACKGROUND_PADDING &&
               nodes[1].style.background == 0x0000ff);
        nodes[1].inline_css = "background-clip:content-box; background-color:blue;"
                              "background:bad; background-clip:padding-box content-box";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.background_clip == SB_BACKGROUND_CONTENT &&
               nodes[1].style.background == 0x0000ff);
        nodes[0].inline_css = "";
        node(&nodes[4], "textarea", 1);
        assert(sb_style_document(&palette) == 0 && nodes[4].style.pre &&
               nodes[4].style.display == SB_INLINE);
        nodes[4].inline_css = "white-space:normal";
        assert(sb_style_document(&palette) == 0 && !nodes[4].style.pre);
        nodes[1].inline_css = "background:#1238; background-color:blue";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.has_background &&
               nodes[1].style.background == 0x0000ff && !nodes[1].style.background_transparency);
        nodes[1].inline_css = "background:rgba(1,2,3,.5) !important; background:transparent";
        assert(sb_style_document(&palette) == 0 && nodes[1].style.has_background &&
               nodes[1].style.background == 0x010203 && nodes[1].style.background_transparency == 127);
        nodes[1].inline_css = "background:red; background:transparent !important; background:blue";
        assert(sb_style_document(&palette) == 0 && !nodes[1].style.has_background &&
               nodes[1].style.background_transparency == 255);
        for (size_t i = 0; i < sizeof(colors) / sizeof(colors[0]); ++i) {
            char declaration[80];
            assert(snprintf(declaration, sizeof(declaration), "color:%s", colors[i].name) > 0);
            nodes[1].inline_css = declaration;
            assert(sb_style_document(&palette) == 0 && nodes[1].style.color == colors[i].rgb);
        }
    }
    {
        sb_node nodes[8];
        sb_document grid = {0};
        grid.arena.view = &view;
        grid.nodes = nodes;
        grid.count = 8;
        node(&nodes[0], "html", 0);
        node(&nodes[1], "div", 0);
        node(&nodes[2], "a", 1);
        node(&nodes[3], "span", 1);
        node(&nodes[4], NULL, 1);
        node(&nodes[5], "span", 2);
        node(&nodes[6], "style", 0);
        node(&nodes[7], NULL, 6);
        nodes[1].classes = "grid";
        nodes[2].href = "#x";
        nodes[3].inline_css = "display:none";
        nodes[6].first = 7;
        nodes[7].text = ".grid {display:grid; grid-template-columns:1fr 2fr;"
                        "grid-template-rows:10px repeat(2, 20px 15px) 20px;"
                        "gap:10px 20px; row-gap:3px !important; gap:4px 8px; column-gap:12px}"
                        "@media (max-width:600px) {.grid {display:flex; "
                        "grid-template-columns:repeat(4, 25px)}}";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid && !nodes[1].style.flex_row &&
               nodes[1].style.display == SB_BLOCK);
        assert(nodes[1].style.grid_count == 2 && nodes[1].style.grid_columns[0] == 1 * SB_FLEX_ONE &&
               nodes[1].style.grid_columns[1] == 2 * SB_FLEX_ONE);
        assert(nodes[1].style.grid_row_count == 6 && nodes[1].style.grid_rows[0] == -10 &&
               nodes[1].style.grid_rows[1] == -20 && nodes[1].style.grid_rows[2] == -15 &&
               nodes[1].style.grid_rows[3] == -20 && nodes[1].style.grid_rows[4] == -15 &&
               nodes[1].style.grid_rows[5] == -20);
        assert(nodes[1].style.row_gap == 3 && nodes[1].style.gap == 12);
        assert(nodes[2].style.display == SB_BLOCK && nodes[3].style.display == SB_NONE &&
               nodes[4].style.display == SB_INLINE && nodes[5].style.display == SB_INLINE);
        assert(sb_style_for_viewport(&grid, 600, 100) == 0);
        assert(!nodes[1].style.grid && nodes[1].style.flex_row && nodes[1].style.grid_count == 4);
        for (int i = 0; i < 4; ++i)
            assert(nodes[1].style.grid_columns[i] == -25);
        nodes[1].inline_css =
            "display:grid; grid-template-columns:10px repeat(2, 20px 15px) 20px;"
            "grid-template-rows:repeat(2, 50px); gap:0 7px; row-gap:9px !important;"
            "column-gap:3px; grid-template-columns:1fr -0.1fr;"
            "grid-template-columns:repeat(9, 1fr); grid-template-columns:repeat(2, auto auto auto auto auto);"
            "grid-template-columns:1.00001fr; grid-template-columns:1fr 2fr 3fr 4fr 5fr 6fr 7fr 8fr "
            "9fr;"
            "grid-template-rows:-1fr; gap:-1px; gap:2px 3px 4px";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid && nodes[1].style.grid_count == 6 &&
               nodes[1].style.grid_columns[0] == -10 && nodes[1].style.grid_columns[1] == -20 &&
               nodes[1].style.grid_columns[2] == -15 && nodes[1].style.grid_columns[3] == -20 &&
               nodes[1].style.grid_columns[4] == -15 && nodes[1].style.grid_columns[5] == -20);
        assert(nodes[1].style.grid_row_count == 2 && nodes[1].style.grid_rows[0] == -50 &&
               nodes[1].style.grid_rows[1] == -50 && nodes[1].style.row_gap == 9 &&
               nodes[1].style.gap == 3);
        nodes[1].inline_css =
            "grid-template-columns:repeat(2, auto 10px) 0fr 0px 0% 1fr;"
            "grid-template-columns:auto bogus;grid-template-columns:auto-flow;"
            "grid-template-columns:repeat(2, auto bogus);"
            "grid-template-columns:minmax(autoX,1fr);grid-template-columns:minmax(1px,auto);"
            "grid-template-rows:30px;grid-template-rows:auto bogus;grid-template-rows:repeat(2,auto bogus);";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 8 && nodes[1].style.grid_columns[0] == SB_GRID_AUTO &&
               nodes[1].style.grid_columns[1] == -10 && nodes[1].style.grid_columns[2] == SB_GRID_AUTO &&
               nodes[1].style.grid_columns[3] == -10 && nodes[1].style.grid_columns[4] == 0 &&
               nodes[1].style.grid_columns[5] == SB_GRID_ZERO && nodes[1].style.grid_columns[6] == SB_GRID_PERCENT &&
               nodes[1].style.grid_columns[7] == SB_FLEX_ONE && nodes[1].style.grid_column_min[0] == 0 &&
               nodes[1].style.grid_row_count == 1 && nodes[1].style.grid_rows[0] == -30);
        nodes[2].inline_css = "grid-template-columns:inherit";
        nodes[1].inline_css = "grid-template-columns:auto !important;grid-template-columns:20px";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_columns[0] == SB_GRID_AUTO && nodes[2].style.grid_columns[0] == SB_GRID_AUTO);
        nodes[1].inline_css = "grid-template:10px/auto repeat(2,1fr auto);grid-template:auto bogus/20px";
        nodes[2].inline_css = "grid-template:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 1 && nodes[1].style.grid_rows[0] == -10 &&
               nodes[1].style.grid_count == 5 && nodes[1].style.grid_columns[0] == SB_GRID_AUTO &&
               nodes[1].style.grid_columns[1] == SB_FLEX_ONE && nodes[1].style.grid_columns[4] == SB_GRID_AUTO &&
               nodes[2].style.grid_columns[4] == SB_GRID_AUTO);
        nodes[1].inline_css = "grid:auto-flow/auto";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 1 && nodes[1].style.grid_columns[0] == SB_GRID_AUTO &&
               nodes[1].style.grid_row_count == 0 && !nodes[1].style.grid_column_flow);
        nodes[1].inline_css = "grid:10px/auto-flow";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 0 && nodes[1].style.grid_row_count == 1 &&
               nodes[1].style.grid_rows[0] == -10 && nodes[1].style.grid_column_flow);
        nodes[1].inline_css = "grid:10px/auto 1fr;grid:10px/auto bogus;grid-template:initial";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 0 && nodes[1].style.grid_row_count == 0);
        nodes[1].inline_css = "grid-template-columns:auto;grid-template-columns:unset";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 0 && nodes[1].style.grid_columns[0] == 0);
        nodes[2].inline_css = "";
        nodes[1].inline_css =
            "grid-template-rows:repeat(2, auto 10px) 0fr 0px 0% 1fr;"
            "grid-template-rows:auto bogus;grid-template-rows:auto-flow;"
            "grid-template-rows:repeat(2, auto bogus);"
            "grid-template-rows:minmax(autoX,1fr);grid-template-rows:minmax(1px,auto);";
        nodes[2].inline_css = "grid-template-rows:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 8 && nodes[1].style.grid_rows[0] == SB_GRID_AUTO &&
               nodes[1].style.grid_rows[1] == -10 && nodes[1].style.grid_rows[2] == SB_GRID_AUTO &&
               nodes[1].style.grid_rows[3] == -10 && nodes[1].style.grid_rows[4] == 0 &&
               nodes[1].style.grid_rows[5] == SB_GRID_ZERO && nodes[1].style.grid_rows[6] == SB_GRID_PERCENT &&
               nodes[1].style.grid_rows[7] == SB_FLEX_ONE && nodes[1].style.grid_row_min[0] == 0 &&
               nodes[2].style.grid_row_count == 8 && nodes[2].style.grid_rows[2] == SB_GRID_AUTO);
        nodes[1].inline_css =
            "grid-template-columns:repeat(2,minmax(AUTO,1fr) minmax(0px,.5fr));"
            "grid-template-rows:minmax(auto,0fr) minmax(auto,2fr);";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 4 && nodes[1].style.grid_columns[0] == SB_FLEX_ONE &&
               nodes[1].style.grid_column_min[0] == 0 && nodes[1].style.grid_column_min[1] == SB_GRID_ZERO &&
               nodes[1].style.grid_column_min[2] == 0 && nodes[1].style.grid_column_min[3] == SB_GRID_ZERO &&
               nodes[1].style.grid_row_count == 2 && nodes[1].style.grid_rows[0] == 0 &&
               nodes[1].style.grid_rows[1] == 2 * SB_FLEX_ONE && nodes[2].style.grid_row_count == 2 &&
               nodes[2].style.grid_rows[1] == 2 * SB_FLEX_ONE);
        nodes[1].inline_css = "grid-template-rows:auto !important;grid-template-rows:20px";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 1 && nodes[1].style.grid_rows[0] == SB_GRID_AUTO &&
               nodes[2].style.grid_rows[0] == SB_GRID_AUTO);
        nodes[1].inline_css = "grid-template:repeat(2,auto 1fr)/auto 10px;grid-template:auto bogus/1fr";
        nodes[2].inline_css = "grid-template:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 4 && nodes[1].style.grid_rows[0] == SB_GRID_AUTO &&
               nodes[1].style.grid_rows[1] == SB_FLEX_ONE && nodes[1].style.grid_rows[2] == SB_GRID_AUTO &&
               nodes[1].style.grid_count == 2 && nodes[1].style.grid_columns[0] == SB_GRID_AUTO &&
               nodes[2].style.grid_rows[2] == SB_GRID_AUTO);
        nodes[1].inline_css = "grid:auto-flow/auto";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 0 && nodes[1].style.grid_columns[0] == SB_GRID_AUTO &&
               !nodes[1].style.grid_column_flow);
        nodes[1].inline_css = "grid:auto/auto-flow dense 2px";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 1 && nodes[1].style.grid_rows[0] == SB_GRID_AUTO &&
               nodes[1].style.grid_count == 0 && nodes[1].style.grid_column_flow && nodes[1].style.grid_dense &&
               nodes[1].style.grid_auto_column_count == 1 && nodes[1].style.grid_auto_columns[0] == -2);
        nodes[1].inline_css = "grid:auto/auto;grid:auto-flow/auto-flow";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_rows[0] == SB_GRID_AUTO && nodes[1].style.grid_columns[0] == SB_GRID_AUTO &&
               nodes[1].style.grid_row_count == 1 && nodes[1].style.grid_count == 1);
        nodes[1].inline_css = "grid-template-rows:auto;grid-template-rows:unset";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 0 && nodes[1].style.grid_rows[0] == 0);
        nodes[1].inline_css = "grid:auto/auto;grid-template:initial";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 0 && nodes[1].style.grid_count == 0);
        nodes[2].inline_css = "";
        nodes[1].inline_css =
            "grid-template-rows:repeat(2,minmax(min-content,1fr) minmax(MIN-CONTENT,.25fr)) minmax(min-content,0fr);"
            "grid-template-columns:8px;grid-template-columns:minmax(min-content,-10%);"
            "grid-template-rows:minmax(min-content,-10%);grid-template-rows:minmax(min-content,20%%);"
            "grid-template-rows:minmax(min-content,auto);grid-template-rows:minmax(min-content,min-contentX);"
            "grid-template-rows:minmax(min-content,1fr) bogus;grid-template-rows:minmax(min-content,-1fr);";
        nodes[2].inline_css = "grid-template-rows:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 5 && nodes[1].style.grid_rows[0] == SB_FLEX_ONE &&
               nodes[1].style.grid_row_min[0] == SB_GRID_MIN_CONTENT && nodes[1].style.grid_rows[1] == 2500 &&
               nodes[1].style.grid_row_min[1] == SB_GRID_MIN_CONTENT && nodes[1].style.grid_rows[4] == 0 &&
               nodes[1].style.grid_row_min[4] == SB_GRID_MIN_CONTENT && nodes[1].style.grid_count == 1 &&
               nodes[1].style.grid_columns[0] == -8 && nodes[2].style.grid_row_min[3] == SB_GRID_MIN_CONTENT);
        nodes[1].inline_css =
            "grid-template-rows:minmax(min-content,min-content) minmax(max-content,min-content);"
            "grid-template-columns:minmax(MIN-CONTENT,MAX-content) minmax(max-content,max-content)";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 2 && nodes[1].style.grid_count == 2);
        for (int j = 0; j < 2; ++j) {
            int min = j == 0 ? SB_GRID_MIN_CONTENT : SB_GRID_MAX_CONTENT;
            assert(nodes[1].style.grid_rows[j] == SB_GRID_MIN_CONTENT &&
                   nodes[2].style.grid_row_min[j] == min &&
                   nodes[1].style.grid_columns[j] == SB_GRID_MAX_CONTENT &&
                   nodes[1].style.grid_column_min[j] == min);
        }
        nodes[1].inline_css = "grid-template-rows:minmax(min-content,2fr) !important;grid-template-rows:1fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_rows[0] == 2 * SB_FLEX_ONE &&
               nodes[1].style.grid_row_min[0] == SB_GRID_MIN_CONTENT && nodes[2].style.grid_row_min[0] == SB_GRID_MIN_CONTENT);
        nodes[1].inline_css = "grid-template:repeat(2,minmax(min-content,1fr))/20px;"
                              "grid-template:minmax(min-content,1fr)/minmax(min-content,-10%)";
        nodes[2].inline_css = "grid-template:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 2 && nodes[1].style.grid_row_min[1] == SB_GRID_MIN_CONTENT &&
               nodes[1].style.grid_columns[0] == -20 && nodes[2].style.grid_row_min[1] == SB_GRID_MIN_CONTENT);
        nodes[1].inline_css = "grid:minmax(min-content,1fr)/auto-flow";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 1 && nodes[1].style.grid_row_min[0] == SB_GRID_MIN_CONTENT &&
               nodes[1].style.grid_count == 0 && nodes[1].style.grid_column_flow);
        nodes[1].inline_css = "grid-template-rows:minmax(min-content,1fr);grid-template-rows:unset";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 0 && nodes[1].style.grid_row_min[0] == 0);
        nodes[1].inline_css = "grid:minmax(min-content,1fr)/auto;grid-template:initial";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 0 && nodes[1].style.grid_count == 0);
        nodes[2].inline_css = "";
        nodes[1].inline_css =
            "grid-template-columns:repeat(2,minmax(min-content,1fr) minmax(MIN-CONTENT,.25fr)) minmax(min-content,0fr);"
            "grid-template-columns:minmax(min-content,-10%);grid-template-columns:minmax(min-content,20%%);"
            "grid-template-columns:minmax(min-content,auto);grid-template-columns:minmax(min-content,min-contentX);"
            "grid-template-columns:minmax(min-content,1fr) bogus;grid-template-columns:minmax(min-content,-1fr);";
        nodes[2].inline_css = "grid-template-columns:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 5 && nodes[1].style.grid_columns[0] == SB_FLEX_ONE &&
               nodes[1].style.grid_column_min[0] == SB_GRID_MIN_CONTENT && nodes[1].style.grid_columns[1] == 2500 &&
               nodes[1].style.grid_column_min[1] == SB_GRID_MIN_CONTENT && nodes[1].style.grid_columns[4] == 0 &&
               nodes[1].style.grid_column_min[4] == SB_GRID_MIN_CONTENT &&
               nodes[2].style.grid_column_min[3] == SB_GRID_MIN_CONTENT);
        nodes[1].inline_css = "grid-template-columns:minmax(min-content,2fr) !important;grid-template-columns:1fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_columns[0] == 2 * SB_FLEX_ONE &&
               nodes[1].style.grid_column_min[0] == SB_GRID_MIN_CONTENT && nodes[2].style.grid_column_min[0] == SB_GRID_MIN_CONTENT);
        nodes[1].inline_css = "grid-template:10px/repeat(2,minmax(min-content,1fr));"
                              "grid-template:20px/minmax(min-content,-10%)";
        nodes[2].inline_css = "grid-template:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_rows[0] == -10 && nodes[1].style.grid_count == 2 &&
               nodes[1].style.grid_column_min[1] == SB_GRID_MIN_CONTENT && nodes[2].style.grid_column_min[1] == SB_GRID_MIN_CONTENT);
        nodes[1].inline_css = "grid:auto-flow/minmax(min-content,1fr)";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 0 && nodes[1].style.grid_count == 1 &&
               nodes[1].style.grid_column_min[0] == SB_GRID_MIN_CONTENT && !nodes[1].style.grid_column_flow);
        nodes[1].inline_css = "grid-template-columns:minmax(min-content,1fr);grid-template-columns:unset";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 0 && nodes[1].style.grid_column_min[0] == 0);
        nodes[1].inline_css = "grid:auto/minmax(min-content,1fr);grid-template:initial";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 0 && nodes[1].style.grid_count == 0);
        nodes[2].inline_css = "";
        nodes[1].inline_css =
            "grid-template-columns:repeat(2,minmax(min-content,10px) minmax(MIN-CONTENT,.5px)) minmax(min-content,0px);"
            "grid-template-rows:repeat(2,minmax(min-content,1pt)) minmax(min-content,1fr);"
            "grid-template-columns:minmax(min-content,20%%);grid-template-columns:minmax(min-content,auto);"
            "grid-template-columns:minmax(min-content,-1px);grid-template-columns:minmax(min-content,10px) bogus;"
            "grid-template-rows:minmax(20%,10px,0);grid-template-rows:minmax(min-content,-10%);";
        nodes[2].inline_css = "grid-template:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 5 && nodes[1].style.grid_columns[0] == -10 &&
               nodes[1].style.grid_column_min[0] == SB_GRID_MIN_CONTENT &&
               nodes[1].style.grid_columns[1] == SB_GRID_FRACTION - 32000 &&
               nodes[1].style.grid_column_min[1] == SB_GRID_MIN_CONTENT &&
               nodes[1].style.grid_columns[2] == -10 && nodes[1].style.grid_columns[4] == SB_GRID_ZERO &&
               nodes[1].style.grid_column_min[4] == SB_GRID_MIN_CONTENT &&
               nodes[2].style.grid_column_min[2] == SB_GRID_MIN_CONTENT);
        assert(nodes[1].style.grid_row_count == 3 && nodes[1].style.grid_rows[0] == SB_GRID_FRACTION - 85333 &&
               nodes[1].style.grid_row_min[0] == SB_GRID_MIN_CONTENT &&
               nodes[1].style.grid_rows[1] == SB_GRID_FRACTION - 85333 &&
               nodes[1].style.grid_row_min[2] == SB_GRID_MIN_CONTENT && nodes[1].style.grid_rows[2] == SB_FLEX_ONE &&
               nodes[2].style.grid_row_min[1] == SB_GRID_MIN_CONTENT);
        nodes[1].inline_css = "grid-template-columns:minmax(min-content,9px) !important;grid-template-columns:2fr;"
                              "grid-template-rows:minmax(min-content,8px);grid-template-rows:20px";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_columns[0] == -9 && nodes[1].style.grid_column_min[0] == SB_GRID_MIN_CONTENT &&
               nodes[1].style.grid_rows[0] == -20 && nodes[1].style.grid_row_min[0] == 0);
        nodes[1].inline_css = "grid-template:minmax(min-content,8px)/repeat(2,minmax(min-content,9px));"
                              "grid-template:minmax(min-content,-10%)/2fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_rows[0] == -8 && nodes[1].style.grid_row_min[0] == SB_GRID_MIN_CONTENT &&
               nodes[1].style.grid_count == 2 && nodes[1].style.grid_columns[1] == -9 &&
               nodes[1].style.grid_column_min[1] == SB_GRID_MIN_CONTENT);
        nodes[1].inline_css = "grid:auto-flow/minmax(min-content,9px)";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 0 && nodes[1].style.grid_columns[0] == -9 &&
               nodes[1].style.grid_column_min[0] == SB_GRID_MIN_CONTENT && !nodes[1].style.grid_column_flow);
        nodes[1].inline_css = "grid:minmax(min-content,8px)/auto-flow";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_rows[0] == -8 && nodes[1].style.grid_row_min[0] == SB_GRID_MIN_CONTENT &&
               nodes[1].style.grid_count == 0 && nodes[1].style.grid_column_flow);
        nodes[1].inline_css = "grid:minmax(min-content,8px)/minmax(min-content,9px);grid-template:initial";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 0 && nodes[1].style.grid_count == 0);
        nodes[2].inline_css = "";
        nodes[1].inline_css = "grid-template-columns:repeat(2, 1fr 2fr) 3fr !important;"
                              "grid-template-columns:none; grid-template-rows:none;"
                              "display:none; gap:6px";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(!nodes[1].style.grid && !nodes[1].style.flex_row &&
               nodes[1].style.display == SB_NONE);
        assert(nodes[1].style.grid_count == 5 && nodes[1].style.grid_columns[0] == 1 * SB_FLEX_ONE &&
               nodes[1].style.grid_columns[1] == 2 * SB_FLEX_ONE && nodes[1].style.grid_columns[2] == 1 * SB_FLEX_ONE &&
               nodes[1].style.grid_columns[3] == 2 * SB_FLEX_ONE && nodes[1].style.grid_columns[4] == 3 * SB_FLEX_ONE &&
               nodes[1].style.grid_row_count == 0 && nodes[1].style.row_gap == 3 &&
               nodes[1].style.gap == 6);
        nodes[1].inline_css =
            "grid-template-columns:10px repeat(2, 1fr 12.5%) -0.00% 1000%;"
            "grid-template-rows:repeat(2, +0% 25.25% 20px);"
            "grid-template-columns:1fr 1000.01%; grid-template-columns:1fr -0.01%;"
            "grid-template-columns:1fr 1.234%; grid-template-columns:1fr 2%oops;"
            "grid-template-columns:repeat(2, 1fr -1%); grid-template-rows:-2fr;"
            "grid-template-rows:5px 1001%";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 7 && nodes[1].style.grid_columns[0] == -10 &&
               nodes[1].style.grid_columns[1] == 1 * SB_FLEX_ONE &&
               nodes[1].style.grid_columns[2] == SB_GRID_PERCENT + 1250 &&
               nodes[1].style.grid_columns[3] == 1 * SB_FLEX_ONE &&
               nodes[1].style.grid_columns[4] == SB_GRID_PERCENT + 1250 &&
               nodes[1].style.grid_columns[5] == SB_GRID_PERCENT &&
               nodes[1].style.grid_columns[6] == SB_GRID_PERCENT + 100000);
        assert(nodes[1].style.grid_row_count == 6);
        for (int i = 0; i < 6; i += 3) {
            assert(nodes[1].style.grid_rows[i] == SB_GRID_PERCENT &&
                   nodes[1].style.grid_rows[i + 1] == SB_GRID_PERCENT + 2525 &&
                   nodes[1].style.grid_rows[i + 2] == -20);
        }
        nodes[1].inline_css =
            "grid-template-columns:33.33% !important; grid-template-columns:2fr;"
            "grid-template-rows:1.20% !important; grid-template-rows:none;";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 1 &&
               nodes[1].style.grid_columns[0] == SB_GRID_PERCENT + 3333 &&
               nodes[1].style.grid_row_count == 1 &&
               nodes[1].style.grid_rows[0] == SB_GRID_PERCENT + 120);
        nodes[1].inline_css =
            "grid-template-columns:repeat(2, .25fr 0fr) 32767fr;"
            "grid-template-rows:-0.0000fr +1.125fr .0001fr 30px;"
            "grid-template-columns:1fr 32767.0001fr;"
            "grid-template-columns:1fr 1.00001fr;"
            "grid-template-columns:repeat(2, 1fr -.1fr);"
            "grid-template-rows:1fr 2frfoo; grid-template-rows:1.fr;";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 5 &&
               nodes[1].style.grid_columns[0] == 2500 &&
               nodes[1].style.grid_columns[1] == 0 &&
               nodes[1].style.grid_columns[2] == 2500 &&
               nodes[1].style.grid_columns[3] == 0 &&
               nodes[1].style.grid_columns[4] == 32767 * SB_FLEX_ONE);
        assert(nodes[1].style.grid_row_count == 4 && nodes[1].style.grid_rows[0] == 0 &&
               nodes[1].style.grid_rows[1] == 11250 && nodes[1].style.grid_rows[2] == 1 &&
               nodes[1].style.grid_rows[3] == -30);
        nodes[1].inline_css =
            "grid-template-columns:repeat(2, .25px 1.5px) 32767px 32766.999999px 0.000001px -0px;"
            "grid-template-rows:minmax(.5px,1.5px) minmax(1pt,2fr) 0.75px;"
            "grid-template-columns:-.000001px;grid-template-columns:32767.000001px;"
            "grid-template-rows:minmax(-.000001px,2fr);";
        nodes[2].inline_css = "grid-template-columns:inherit;grid-template-rows:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 8 &&
               nodes[1].style.grid_columns[0] == SB_GRID_FRACTION - 16000 &&
               nodes[1].style.grid_columns[1] == SB_GRID_FRACTION - 96000 &&
               nodes[1].style.grid_columns[2] == SB_GRID_FRACTION - 16000 &&
               nodes[1].style.grid_columns[3] == SB_GRID_FRACTION - 96000 &&
               nodes[1].style.grid_columns[4] == -32767 &&
               nodes[1].style.grid_columns[5] == SB_GRID_FRACTION - 2097087999 &&
               nodes[1].style.grid_columns[6] == SB_GRID_FRACTION &&
               nodes[1].style.grid_columns[7] == SB_GRID_ZERO &&
               nodes[2].style.grid_columns[5] == nodes[1].style.grid_columns[5]);
        assert(nodes[1].style.grid_row_count == 3 &&
               nodes[1].style.grid_row_min[0] == SB_GRID_FRACTION - 32000 &&
               nodes[1].style.grid_rows[0] == SB_GRID_FRACTION - 96000 &&
               nodes[1].style.grid_row_min[1] == SB_GRID_FRACTION - 85333 &&
               nodes[1].style.grid_rows[1] == 2 * SB_FLEX_ONE &&
               nodes[1].style.grid_rows[2] == SB_GRID_FRACTION - 48000 &&
               nodes[2].style.grid_row_min[1] == nodes[1].style.grid_row_min[1]);
        nodes[1].inline_css = "grid-auto-rows:.5px 1pt 0px;grid-auto-columns:1.25px 32767px;"
                              "grid-auto-rows:-.1px;grid-auto-columns:32767.1px";
        nodes[2].inline_css = "grid-auto-rows:inherit;grid-auto-columns:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_auto_row_count == 3 &&
               nodes[1].style.grid_auto_rows[0] == SB_GRID_FRACTION - 32000 &&
               nodes[1].style.grid_auto_rows[1] == SB_GRID_FRACTION - 85333 &&
               nodes[1].style.grid_auto_rows[2] == SB_GRID_ZERO &&
               nodes[1].style.grid_auto_column_count == 2 &&
               nodes[1].style.grid_auto_columns[0] == SB_GRID_FRACTION - 80000 &&
               nodes[1].style.grid_auto_columns[1] == -32767 &&
               nodes[2].style.grid_auto_columns[0] == SB_GRID_FRACTION - 80000);
        nodes[1].inline_css = "grid:1.25px/repeat(2,.5px 2px)";
        nodes[2].inline_css = "grid:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_rows[0] == SB_GRID_FRACTION - 80000 &&
               nodes[1].style.grid_count == 4 && nodes[1].style.grid_columns[0] == SB_GRID_FRACTION - 32000 &&
               nodes[1].style.grid_columns[1] == -2 && nodes[2].style.grid_columns[2] == SB_GRID_FRACTION - 32000);
        nodes[2].inline_css = "";
        nodes[1].inline_css =
            "grid-template-columns:repeat(2, minmax(0,1fr) minmax(12.5%, .25fr)) 2fr;"
            "grid-template-rows:minmax(20px, 2fr) minmax(-0.00%, 0fr) minmax(-0px, 1fr);"
            "grid-template-columns:minmax(1fr,2fr);"
            "grid-template-columns:minmax(-1px,2fr);"
            "grid-template-columns:repeat(2, minmax(-1%, 2px));"
            "grid-template-columns:minmax(1000.01%,1fr);"
            "grid-template-rows:minmax(2px, -1fr);"
            "grid-template-rows:minmax(2px 1fr);"
            "grid-template-rows:minmax(--0,1fr);grid-template-rows:minmax(+-0,1fr);"
            "grid-template-rows:minmax(--0px,1fr);grid-template-rows:minmax(+-0%,1fr);grid-template-rows:minmax(++0px,1fr);";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 5 && nodes[1].style.grid_columns[0] == SB_FLEX_ONE &&
               nodes[1].style.grid_column_min[0] == SB_GRID_ZERO &&
               nodes[1].style.grid_columns[1] == 2500 &&
               nodes[1].style.grid_column_min[1] == SB_GRID_PERCENT + 1250 &&
               nodes[1].style.grid_columns[2] == SB_FLEX_ONE &&
               nodes[1].style.grid_column_min[2] == SB_GRID_ZERO &&
               nodes[1].style.grid_columns[3] == 2500 &&
               nodes[1].style.grid_column_min[3] == SB_GRID_PERCENT + 1250 &&
               nodes[1].style.grid_columns[4] == 2 * SB_FLEX_ONE &&
               nodes[1].style.grid_column_min[4] == 0);
        assert(nodes[1].style.grid_row_count == 3 && nodes[1].style.grid_rows[0] == 2 * SB_FLEX_ONE &&
               nodes[1].style.grid_row_min[0] == -20 && nodes[1].style.grid_rows[1] == 0 &&
               nodes[1].style.grid_row_min[1] == SB_GRID_PERCENT &&
               nodes[1].style.grid_rows[2] == SB_FLEX_ONE && nodes[1].style.grid_row_min[2] == SB_GRID_ZERO);
        nodes[1].inline_css =
            "grid-template-columns:repeat(2, minmax(10px,20px) minmax(0,0px));"
            "grid-template-rows:minmax(30px,10px) minmax(1in,2in);"
            "grid-template-columns:minmax(1%,2px) bogus;grid-template-columns:minmax(1px,-2%);"
            "grid-template-columns:minmax(1px,-2px);grid-template-rows:minmax(1px,auto);";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 4 && nodes[1].style.grid_columns[0] == -20 &&
               nodes[1].style.grid_column_min[0] == -10 && nodes[1].style.grid_columns[1] == SB_GRID_ZERO &&
               nodes[1].style.grid_column_min[1] == SB_GRID_ZERO && nodes[1].style.grid_columns[2] == -20 &&
               nodes[1].style.grid_column_min[2] == -10 && nodes[1].style.grid_columns[3] == SB_GRID_ZERO);
        assert(nodes[1].style.grid_row_count == 2 && nodes[1].style.grid_rows[0] == -10 &&
               nodes[1].style.grid_row_min[0] == -30 && nodes[1].style.grid_rows[1] == -192 &&
               nodes[1].style.grid_row_min[1] == -96);
        nodes[1].inline_css = "grid-template:minmax(auto,0%) minmax(max-content,20%)/repeat(2,minmax(min-content,10%))";
        nodes[2].inline_css = "grid-template:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_min[0] == SB_GRID_AUTO && nodes[1].style.grid_rows[0] == SB_GRID_PERCENT &&
               nodes[1].style.grid_row_min[1] == SB_GRID_MAX_CONTENT &&
               nodes[1].style.grid_rows[1] == SB_GRID_PERCENT + 2000);
        assert(nodes[2].style.grid_count == 2 && nodes[2].style.grid_column_min[1] == SB_GRID_MIN_CONTENT &&
               nodes[2].style.grid_columns[1] == SB_GRID_PERCENT + 1000);
        nodes[1].inline_css = "grid:auto-flow minmax(1.25em, 3em) 2px / minmax(1em, 2em);font-size:10px;"
                              "grid-auto-rows:minmax(1em,-2px);grid-auto-rows:minmax(1em,20px) bogus;"
                              "grid-auto-columns:minmax(12.5%,1.5em);grid-auto-columns:minmax(2fr,3em)";
        nodes[2].inline_css = "grid:inherit;font-size:20px";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_auto_row_count == 2 && nodes[1].style.grid_auto_rows[0] == -30 &&
               nodes[1].style.grid_auto_rows[SB_GRID_COLUMNS] == SB_GRID_FRACTION - 800000 &&
               nodes[1].style.grid_auto_rows[1] == -2 && nodes[1].style.grid_auto_rows[SB_GRID_COLUMNS + 1] == 0);
        assert(nodes[2].style.grid_column_min[0] == -10 && nodes[2].style.grid_columns[0] == -20 &&
               nodes[2].style.grid_auto_rows[0] == -30 && nodes[2].style.grid_auto_columns[0] == -15 &&
               nodes[2].style.grid_auto_columns[SB_GRID_COLUMNS] == SB_GRID_PERCENT + 1250);
        nodes[1].inline_css = "grid:auto-flow fit-content(1.5em) minmax(5px, max-content) / 20px;font-size:10px;"
                              "grid-auto-columns:minmax(auto,25%) minmax(min-content,10px);"
                              "grid-auto-rows:fit-content(2fr);grid-auto-rows:minmax(1px,1fr);"
                              "grid-auto-columns:fit-content(-2px);grid-auto-columns:minmax(auto,1px) bogus";
        nodes[2].inline_css = "grid:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[2].style.grid_auto_row_count == 2 && nodes[2].style.grid_auto_rows[0] == -15 &&
               nodes[2].style.grid_auto_rows[SB_GRID_COLUMNS] == SB_GRID_FIT &&
               nodes[2].style.grid_auto_rows[1] == SB_GRID_MAX_CONTENT &&
               nodes[2].style.grid_auto_rows[SB_GRID_COLUMNS + 1] == -5);
        assert(nodes[2].style.grid_auto_column_count == 2 && nodes[2].style.grid_auto_columns[0] == SB_GRID_PERCENT + 2500 &&
               nodes[2].style.grid_auto_columns[SB_GRID_COLUMNS] == SB_GRID_AUTO &&
               nodes[2].style.grid_auto_columns[1] == -10 &&
               nodes[2].style.grid_auto_columns[SB_GRID_COLUMNS + 1] == SB_GRID_MIN_CONTENT);
        nodes[1].inline_css = "grid-template:minmax(20%,10px)/repeat(2,minmax(1%,2px)) minmax(1px,2%);"
                              "grid-template-rows:minmax(1000.01%,1px);grid-template-columns:minmax(2px,1000.01%)";
        nodes[2].inline_css = "grid-template:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 1 && nodes[1].style.grid_row_min[0] == SB_GRID_PERCENT + 2000 &&
               nodes[1].style.grid_rows[0] == -10 && nodes[2].style.grid_row_min[0] == SB_GRID_PERCENT + 2000);
        assert(nodes[1].style.grid_count == 3 && nodes[1].style.grid_column_min[1] == SB_GRID_PERCENT + 100 &&
               nodes[1].style.grid_columns[1] == -2 && nodes[1].style.grid_column_min[2] == -1 &&
               nodes[1].style.grid_columns[2] == SB_GRID_PERCENT + 200 &&
               nodes[2].style.grid_columns[2] == SB_GRID_PERCENT + 200);
        nodes[1].inline_css = "grid-template:minmax(4px,8px)/minmax(5px,9px) !important;"
                              "grid:1fr/2fr;grid-template-rows:none";
        nodes[2].inline_css = "grid-template:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_rows[0] == -8 && nodes[1].style.grid_row_min[0] == -4 &&
               nodes[1].style.grid_columns[0] == -9 && nodes[1].style.grid_column_min[0] == -5 &&
               nodes[2].style.grid_rows[0] == -8 && nodes[2].style.grid_row_min[0] == -4 &&
               nodes[2].style.grid_columns[0] == -9 && nodes[2].style.grid_column_min[0] == -5);
        nodes[1].inline_css = "grid:minmax(2px,3px)/minmax(4px,5px);grid-template:unset";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 0 && nodes[1].style.grid_row_count == 0 &&
               nodes[1].style.grid_column_min[0] == 0 && nodes[1].style.grid_row_min[0] == 0);
        nodes[2].inline_css = "";
        nodes[1].inline_css =
            "grid-template-columns:minmax(3px,1fr) !important;grid-template-columns:2fr;"
            "grid-template-rows:minmax(4px,1fr);grid-template-rows:2fr;";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_column_min[0] == -3 && nodes[1].style.grid_columns[0] == SB_FLEX_ONE &&
               nodes[1].style.grid_row_min[0] == 0 && nodes[1].style.grid_rows[0] == 2 * SB_FLEX_ONE);
        nodes[1].inline_css = "grid-template-columns:minmax(1px,1fr);grid-template-columns:none";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 0 && nodes[1].style.grid_column_min[0] == 0);
        nodes[1].inline_css =
            "grid-template:repeat(2,minmax(10px,1fr))/25% 2fr;gap:7px;"
            "grid:1fr/1fr/bogus;grid-template:2fr/invalid;"
            "grid-template:invalid/3fr;grid:auto-flow 1fr/20px;";
        nodes[2].inline_css = "grid-template:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 2 && nodes[1].style.grid_rows[0] == SB_FLEX_ONE &&
               nodes[1].style.grid_row_min[0] == -10 && nodes[1].style.grid_row_min[1] == -10 &&
               nodes[1].style.grid_count == 2 && nodes[1].style.grid_columns[0] == SB_GRID_PERCENT + 2500 &&
               nodes[1].style.grid_columns[1] == 2 * SB_FLEX_ONE && nodes[1].style.gap == 7 &&
               nodes[1].style.row_gap == 3);
        assert(nodes[2].style.grid_row_count == 2 && nodes[2].style.grid_row_min[1] == -10 &&
               nodes[2].style.grid_count == 2 && nodes[2].style.grid_columns[0] == SB_GRID_PERCENT + 2500);
        nodes[2].inline_css = "grid-template-columns:inherit;grid-template-rows:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[2].style.grid_row_count == 2 && nodes[2].style.grid_row_min[0] == -10 &&
               nodes[2].style.grid_count == 2 && nodes[2].style.grid_columns[1] == 2 * SB_FLEX_ONE);
        nodes[1].inline_css = "grid-template-rows:3fr !important;grid:4fr/5fr;"
                              "grid-template-columns:6fr !important;grid-template:7fr/8fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_rows[0] == 3 * SB_FLEX_ONE &&
               nodes[1].style.grid_columns[0] == 6 * SB_FLEX_ONE);
        nodes[1].inline_css = "grid-template-rows:3fr !important;gap:7px;grid:4fr/5fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_rows[0] == 3 * SB_FLEX_ONE &&
               nodes[1].style.grid_columns[0] == 5 * SB_FLEX_ONE &&
               nodes[1].style.gap == 7 && nodes[1].style.row_gap == 3);
        nodes[1].inline_css = "grid-template-columns:3fr !important;grid-template:4fr/5fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_rows[0] == 4 * SB_FLEX_ONE &&
               nodes[1].style.grid_columns[0] == 3 * SB_FLEX_ONE);
        nodes[1].inline_css = "grid: none / 2fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 0 && nodes[1].style.grid_count == 1 &&
               nodes[1].style.grid_columns[0] == 2 * SB_FLEX_ONE);
        nodes[1].inline_css = "grid-template:1fr/none";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_count == 1 && nodes[1].style.grid_rows[0] == SB_FLEX_ONE &&
               nodes[1].style.grid_count == 0);
        nodes[1].inline_css = "grid: none / 2fr;grid-template:1fr/none;grid-template:unset";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 0 && nodes[1].style.grid_row_count == 0);
        nodes[1].inline_css = "grid:1fr/2fr;grid-template-columns:initial;grid-template-rows:unset";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_count == 0 && nodes[1].style.grid_row_count == 0);
        nodes[2].inline_css = "";
        nodes[1].inline_css =
            "grid-auto-rows:10px 12.5% -0px -0%;grid-auto-columns:33.33%;"
            "grid-template:1fr/2fr;grid-auto-rows:1px -1px;"
            "grid-auto-rows:1fr;grid-auto-rows:1.234%;"
            "grid-auto-rows:1px 2px 3px 4px 5px 6px 7px 8px 9px;"
            "grid-auto-columns:1px -2px;grid-auto-columns:--0px;grid-auto-columns:++0%;";
        nodes[2].inline_css = "grid-auto-rows:inherit;grid-auto-columns:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_auto_row_count == 4 && nodes[1].style.grid_auto_rows[0] == -10 &&
               nodes[1].style.grid_auto_rows[1] == SB_GRID_PERCENT + 1250 &&
               nodes[1].style.grid_auto_rows[2] == SB_GRID_ZERO &&
               nodes[1].style.grid_auto_rows[3] == SB_GRID_PERCENT &&
               nodes[1].style.grid_auto_column_count == 1 && nodes[1].style.grid_auto_columns[0] == SB_GRID_PERCENT + 3333);
        assert(nodes[2].style.grid_auto_row_count == 4 && nodes[2].style.grid_auto_rows[1] == SB_GRID_PERCENT + 1250 &&
               nodes[2].style.grid_auto_column_count == 1 && nodes[2].style.grid_auto_columns[0] == SB_GRID_PERCENT + 3333);
        nodes[1].inline_css = "grid-auto-rows:1px auto 2px;grid-auto-rows:1px autoX;"
                              "grid-auto-columns:1px auto;grid-auto-columns:autoX 2px";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_auto_row_count == 3 && nodes[1].style.grid_auto_rows[0] == -1 &&
               nodes[1].style.grid_auto_rows[1] == SB_GRID_AUTO && nodes[1].style.grid_auto_rows[2] == -2 &&
               nodes[1].style.grid_auto_column_count == 2 && nodes[1].style.grid_auto_columns[0] == -1 &&
               nodes[1].style.grid_auto_columns[1] == SB_GRID_AUTO);
        nodes[1].inline_css = "grid-auto-rows:4px !important;grid-auto-columns:5px;grid:1fr/2fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_auto_row_count == 1 && nodes[1].style.grid_auto_rows[0] == -4 &&
               nodes[1].style.grid_auto_column_count == 0);
        nodes[1].inline_css = "grid-auto-rows:4px;grid-auto-columns:5px !important;grid:1fr/2fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_auto_row_count == 0 && nodes[1].style.grid_auto_column_count == 1 && nodes[1].style.grid_auto_columns[0] == -5);
        nodes[1].inline_css = "grid-auto-rows:4px;grid-auto-columns:5px;grid:1fr/invalid";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_auto_row_count == 1 && nodes[1].style.grid_auto_rows[0] == -4 &&
               nodes[1].style.grid_auto_column_count == 1 && nodes[1].style.grid_auto_columns[0] == -5);
        nodes[2].inline_css = "grid:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[2].style.grid_auto_row_count == 1 && nodes[2].style.grid_auto_rows[0] == -4 &&
               nodes[2].style.grid_auto_column_count == 1 && nodes[2].style.grid_auto_columns[0] == -5);
        nodes[1].inline_css = "grid-auto-rows:4px;grid-auto-columns:5px;grid-auto-rows:unset;grid-auto-columns:initial";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_auto_row_count == 0 && nodes[1].style.grid_auto_column_count == 0);
        nodes[2].inline_css = "";
        nodes[1].inline_css = "grid-auto-flow:dense column;grid-auto-flow:column column;"
                              "grid-auto-flow:dense dense;grid-auto-flow:sideways";
        nodes[2].inline_css = "grid-auto-flow:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_column_flow && nodes[1].style.grid_dense &&
               nodes[2].style.grid_column_flow && nodes[2].style.grid_dense);
        nodes[1].inline_css = "grid-auto-flow:column dense;grid-template:1fr/2fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_column_flow && nodes[1].style.grid_dense);
        nodes[1].inline_css = "grid-auto-flow:column dense;grid:1fr/2fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(!nodes[1].style.grid_column_flow && !nodes[1].style.grid_dense);
        nodes[1].inline_css = "grid-auto-flow:column dense !important;grid:1fr/2fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_column_flow && nodes[1].style.grid_dense);
        nodes[1].inline_css = "grid:repeat(2,20px)/dense auto-flow 12.5%";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_column_flow && nodes[1].style.grid_dense && nodes[1].style.grid_row_count == 2 &&
               nodes[1].style.grid_rows[0] == -20 && nodes[1].style.grid_count == 0 &&
               nodes[1].style.grid_auto_column_count == 1 && nodes[1].style.grid_auto_columns[0] == SB_GRID_PERCENT + 1250 &&
               nodes[1].style.grid_auto_row_count == 0);
        nodes[1].inline_css = "grid:auto-flow dense 15px/repeat(2,1fr)";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(!nodes[1].style.grid_column_flow && nodes[1].style.grid_dense && nodes[1].style.grid_row_count == 0 &&
               nodes[1].style.grid_count == 2 && nodes[1].style.grid_auto_column_count == 0 &&
               nodes[1].style.grid_auto_row_count == 1 && nodes[1].style.grid_auto_rows[0] == -15);
        nodes[1].inline_css = "grid:auto-flow 15px/1fr;grid:auto-flow dense dense 10px/2fr;"
                              "grid:auto-flow 1fr/2fr;grid:1fr/auto-flow 1px -2px";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_auto_rows[0] == -15 && nodes[1].style.grid_columns[0] == SB_FLEX_ONE);
        nodes[1].inline_css = "grid-auto-flow:column dense;grid-auto-flow:unset";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(!nodes[1].style.grid_column_flow && !nodes[1].style.grid_dense);
        nodes[1].inline_css = "grid-auto-flow:dense"; nodes[2].inline_css = "grid:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(!nodes[1].style.grid_column_flow && nodes[1].style.grid_dense &&
               !nodes[2].style.grid_column_flow && nodes[2].style.grid_dense);
        nodes[1].inline_css = "grid-auto-flow:dense;grid-auto-flow:initial";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(!nodes[1].style.grid_dense && !nodes[2].style.grid_dense);
        nodes[2].inline_css = "";
        nodes[1].inline_css = "grid-auto-columns:10px 12.5% -0px -0%;"
                              "grid-auto-columns:1px -1px;grid-auto-columns:1px 1fr;";
        nodes[2].inline_css = "grid-auto-columns:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_auto_column_count == 4 && nodes[1].style.grid_auto_columns[0] == -10 &&
               nodes[1].style.grid_auto_columns[1] == SB_GRID_PERCENT + 1250 &&
               nodes[1].style.grid_auto_columns[2] == SB_GRID_ZERO &&
               nodes[1].style.grid_auto_columns[3] == SB_GRID_PERCENT &&
               nodes[2].style.grid_auto_column_count == 4 && nodes[2].style.grid_auto_columns[1] == SB_GRID_PERCENT + 1250);
        nodes[1].inline_css = "grid:10px/auto-flow 1px 20% 0px";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_column_flow && nodes[1].style.grid_auto_column_count == 3 &&
               nodes[1].style.grid_auto_columns[0] == -1 && nodes[1].style.grid_auto_columns[1] == SB_GRID_PERCENT + 2000 &&
               nodes[1].style.grid_auto_columns[2] == SB_GRID_ZERO);
        nodes[1].inline_css = "grid:auto-flow 2px 30%/1fr";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(!nodes[1].style.grid_column_flow && nodes[1].style.grid_auto_row_count == 2 &&
               nodes[1].style.grid_auto_rows[0] == -2 && nodes[1].style.grid_auto_rows[1] == SB_GRID_PERCENT + 3000);
        nodes[1].inline_css = "grid-template:-0px 0%/repeat(2,0 .0001fr);grid-template-columns:++0px;grid-template-rows:+-0%";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_rows[0] == SB_GRID_ZERO && nodes[1].style.grid_rows[1] == SB_GRID_PERCENT &&
               nodes[1].style.grid_columns[0] == SB_GRID_ZERO && nodes[1].style.grid_columns[1] == 1 &&
               nodes[1].style.grid_columns[2] == SB_GRID_ZERO && nodes[1].style.grid_columns[3] == 1);
        nodes[2].inline_css = "";
        nodes[1].inline_css = "grid-row:2 / span 3;grid-column:4 span / +9;"
                              "grid-row:1/0;grid-column:span 0 / 3;grid-row-start:-1px;"
                              "grid-column-end:2.0;grid-row-end:--2;grid-row:2/3/4;";
        nodes[2].inline_css = "grid-row:inherit;grid-column-start:inherit;grid-column-end:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == 2 && nodes[1].style.grid_row_end == -3 &&
               nodes[1].style.grid_column_start == -4 && nodes[1].style.grid_column_end == 9 &&
               nodes[2].style.grid_row_start == 2 && nodes[2].style.grid_row_end == -3 &&
               nodes[2].style.grid_column_start == -4 && nodes[2].style.grid_column_end == 9);
        nodes[1].inline_css = "grid-row-start:3 !important;grid-row:4/5;"
                              "grid-column:span 1/7;grid-column-end:8 !important;grid-column:6/9";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == 3 && nodes[1].style.grid_row_end == 5 &&
               nodes[1].style.grid_column_start == 6 && nodes[1].style.grid_column_end == 8);
        nodes[1].inline_css = "grid-row:span 1;grid-column:2147483647/span 2147483647;"
                              "grid-column:2147483648/1;grid-row-start:span -1;"
                              "grid-row-end:span span;grid-row-start:++1;grid-row:inherit/2;grid-row:span;grid-row:1/span";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == -1 && nodes[1].style.grid_row_end == 0 &&
               nodes[1].style.grid_column_start == INT_MAX && nodes[1].style.grid_column_end == -INT_MAX);
        nodes[1].inline_css = "grid-row:2/3;grid-column:4/5;grid-row:unset;grid-column-start:initial;grid-column-end:auto";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == 0 && nodes[1].style.grid_row_end == 0 &&
               nodes[1].style.grid_column_start == 0 && nodes[1].style.grid_column_end == 0);
        nodes[1].inline_css = "grid-area:2/3/4/5";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == 2 && nodes[1].style.grid_column_start == 3 &&
               nodes[1].style.grid_row_end == 4 && nodes[1].style.grid_column_end == 5);
        nodes[1].inline_css = "grid-area:2/3/4/5;grid-area:6/7/8";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == 6 && nodes[1].style.grid_column_start == 7 &&
               nodes[1].style.grid_row_end == 8 && nodes[1].style.grid_column_end == 0);
        nodes[1].inline_css = "grid-area:2/3/4/5;grid-area:6/7";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == 6 && nodes[1].style.grid_column_start == 7 &&
               nodes[1].style.grid_row_end == 0 && nodes[1].style.grid_column_end == 0);
        nodes[1].inline_css = "grid-area:2/3/4/5;grid-area:span 6";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == -6 && nodes[1].style.grid_column_start == 0 &&
               nodes[1].style.grid_row_end == 0 && nodes[1].style.grid_column_end == 0);
        nodes[1].inline_css = "grid-area:2/3/4/5;grid-area:1/2/3/4/5;grid-area:1//3;"
                              "grid-area:1/2/;grid-area:1/0/3/4;grid-area:1/inherit;grid-area:name;"
                              "grid-area:1/2/3/2147483648 !important";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == 2 && nodes[1].style.grid_column_start == 3 &&
               nodes[1].style.grid_row_end == 4 && nodes[1].style.grid_column_end == 5);
        nodes[1].inline_css = "grid-row-start:8 !important;grid-area:1/2/3/4;"
                              "grid-column-end:9 !important;grid-area:5/6/span 2/7";
        nodes[2].inline_css = "grid-area:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == 8 && nodes[1].style.grid_column_start == 6 &&
               nodes[1].style.grid_row_end == -2 && nodes[1].style.grid_column_end == 9 &&
               nodes[2].style.grid_row_start == 8 && nodes[2].style.grid_column_start == 6 &&
               nodes[2].style.grid_row_end == -2 && nodes[2].style.grid_column_end == 9);
        nodes[1].inline_css = "grid-area:1/2/3/4 !important;grid-row:5/6;grid-column:7/8;"
                              "grid-column-start:9 !important";
        nodes[2].inline_css = "grid-area:unset";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == 1 && nodes[1].style.grid_column_start == 9 &&
               nodes[1].style.grid_row_end == 3 && nodes[1].style.grid_column_end == 4 &&
               nodes[2].style.grid_row_start == 0 && nodes[2].style.grid_column_start == 0 &&
               nodes[2].style.grid_row_end == 0 && nodes[2].style.grid_column_end == 0);
        nodes[2].inline_css = "grid-area:initial";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[2].style.grid_row_start == 0 && nodes[2].style.grid_column_start == 0 &&
               nodes[2].style.grid_row_end == 0 && nodes[2].style.grid_column_end == 0);
        nodes[2].inline_css = "";
        nodes[1].inline_css = "grid-area:-2 / span 2 / -3 / -2147483647;"
                              "grid-row-start:span -1;grid-column-start:-0;grid-column-end:--1;";
        nodes[2].inline_css = "grid-area:inherit";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == -2 && nodes[1].style.grid_column_start == -2 &&
               nodes[1].style.grid_row_end == -3 && nodes[1].style.grid_column_end == -INT_MAX &&
               nodes[1].style.grid_negative == (1 | 2 | 8) && nodes[2].style.grid_negative == (1 | 2 | 8) &&
               nodes[2].style.grid_column_start == -2 && nodes[2].style.grid_row_end == -3);
        nodes[1].inline_css = "grid-row-start:-2 !important;grid-row:span 2/-4;"
                              "grid-column:-3/span 3;grid-column-start:3";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == -2 && nodes[1].style.grid_row_end == -4 &&
               nodes[1].style.grid_column_start == 3 && nodes[1].style.grid_column_end == -3 &&
               nodes[1].style.grid_negative == 3);
        nodes[1].inline_css = "grid-row:-1/-2;grid-row-start:span 1;grid-row-end:auto";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid_row_start == -1 && nodes[1].style.grid_row_end == 0 &&
               nodes[1].style.grid_negative == 0);
        nodes[2].inline_css = "";
        nodes[1].inline_css = "display:grid; grid-template-columns:none !important; gap:0";
        assert(sb_style_for_viewport(&grid, 800, 100) == 0);
        assert(nodes[1].style.grid && nodes[1].style.grid_count == 0 &&
               nodes[1].style.row_gap == 3 && nodes[1].style.gap == 0);
    }
    overflow_wrap(&view);
    line_heights(&view);
    n[8].inline_css = "";
    n[3].text = "a {color:#123456} p {color:#123456}";
    view.limits.rules = 1;
    assert(sb_style_document(&doc) == -1 && view.error);
    sb_release(&doc.arena);
    puts("CSS tests passed");
    return 0;
}
