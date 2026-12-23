#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void node(sb_node *n, const char *tag, size_t parent) {
    memset(n, 0, sizeof *n);
    n->tag = tag;
    n->text = n->id = n->classes = n->inline_css = "";
    n->parent = parent;
}
static void selectors(sb_view *view) {
    sb_node n[10];
    sb_document doc = {.nodes = n, .count = 10};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "style", 0); node(&n[2], NULL, 1);
    node(&n[3], "body", 0); node(&n[4], "div", 3); node(&n[5], "p", 4);
    node(&n[6], NULL, 4); node(&n[7], "p", 4); node(&n[8], "span", 7);
    node(&n[9], "p", 4);
    n[0].first = 1; n[1].next = 3; n[1].first = 2; n[3].first = 4;
    n[4].first = 5; n[5].next = 6; n[6].next = 7; n[7].next = 9; n[7].first = 8;
    n[4].classes = "box"; n[5].classes = "alpha"; n[7].classes = "beta";
    n[7].id = "chosen"; n[9].classes = "gamma"; n[6].text = " ";
    sb_attr data = {.name = "data", .value = "x"};
    n[7].attributes = &data;
    n[2].text =
        ".box > p:is(.alpha, [data=x]){width:11px}"
        "p:not(.alpha, [data=x]){height:12px}"
        "p.beta{padding:4px} :where(#chosen).beta{padding:3px}"
        "p:is(.alpha,#never){color:red} p.alpha{color:blue}"
        "p:not(#never,.gamma){background:green} p.alpha{background:blue}"
        ":is(.box > p.alpha, .box > p.beta + p.gamma){border:2px solid red}"
        "p:is(:where(.alpha,.gamma),:not(.beta,.gamma)){margin-left:7px}"
        "p:is(:unknown,.beta){margin-right:8px}"
        "p:where(:unknown,.gamma){margin-top:9px}"
        "p:not(.alpha,:unknown){margin-bottom:10px}"
        "p:not(:unknown,.beta),p.gamma{min-height:20px}"
        "p:is(:unknown,:also-unknown){max-height:25px}"
        "p:is(:first-child,[data=x]):not(:last-child){min-width:13px}"
        ".box > p:is(.beta + .gamma, :first-child){max-width:14px}"
        "p:is(.box > p.beta) > span{height:15px}";
    assert(!sb_style_document(&doc));
    assert(n[5].style.width == 11 && n[7].style.width == 11 && !n[9].style.width);
    assert(!n[5].style.height && !n[7].style.height && n[9].style.height == 12);
    assert(n[7].style.padding[0] == 4);
    assert(n[5].style.color == 0xff0000 && n[5].style.has_background &&
           n[5].style.background == 0x008000);
    assert(n[5].style.border == 2 && !n[7].style.border && n[9].style.border == 2);
    assert(n[5].style.margin[3] == 7 && !n[7].style.margin[3] && n[9].style.margin[3] == 7);
    assert(!n[5].style.margin[1] && n[7].style.margin[1] == 8 && !n[9].style.margin[1]);
    assert(n[9].style.margin[0] == 9 && !n[5].style.margin[2] && !n[7].style.margin[2] &&
           !n[9].style.margin[2]);
    assert(!n[5].style.min_height && !n[7].style.min_height && !n[9].style.min_height &&
           !n[5].style.max_height && !n[7].style.max_height && !n[9].style.max_height);
    assert(n[5].style.min_width == 13 && n[7].style.min_width == 13 && !n[9].style.min_width);
    assert(n[5].style.max_width == 14 && !n[7].style.max_width && n[9].style.max_width == 14);
    assert(n[8].style.height == 15);

    /* Invalid branches are discarded in :is/:where, but not in :not;
     * an entirely invalid outer selector list leaves its fallback in place. */
    n[2].text = "p{color:#123456}p:is(:unsupported,.beta){color:green}"
                "p:not(.alpha,:unsupported){color:red !important}"
                "p:where(:unsupported,.gamma){background:blue}"
                "p:not(.alpha,:unsupported),p.gamma{color:red !important}";
    assert(!sb_style_document(&doc));
    assert(n[5].style.color == 0x123456 && n[7].style.color == 0x008000 &&
           n[9].style.color == 0x123456 && n[9].style.background == 0x0000ff);
    /* Empty forgiving lists are valid and match nothing, including when
     * nested inside negation. An empty :not() invalidates its whole group. */
    data.value = "x,)y";
    n[2].text = ":is(:root){border:3px solid blue}"
                ":scope > body{height:19px} :scope .box{width:11px}"
                ".box:scope{height:24px}"
                "p{color:#123456}p:is(){height:20px}p:where(){padding:9px}"
                "p:not(:is(),:where()){width:21px}"
                "p:not(),p.gamma{background:red}"
                "p:is(#never:unsupported,.alpha){color:red}p.alpha{color:blue}"
                "p:is([data='x,)y'],.alpha){margin-left:6px}";
    assert(!sb_style_document(&doc));
    assert(n[0].style.border == 3 && n[0].style.border_color == 0x0000ff);
    assert(n[3].style.height == 19 && n[4].style.width == 11 && !n[4].style.height);
    assert(n[5].style.width == 21 && n[7].style.width == 21 && n[9].style.width == 21);
    assert(!n[5].style.height && !n[7].style.padding[0] && !n[9].style.has_background);
    assert(n[5].style.color == 0x0000ff && n[7].style.color == 0x123456);
    assert(n[5].style.margin[3] == 6 && n[7].style.margin[3] == 6 && !n[9].style.margin[3]);
    sb_release(&doc.arena);
}
static void links_and_namespaces(sb_view *view) {
    sb_node n[9];
    sb_document doc = {.nodes = n, .count = 9};
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "style", 0); node(&n[2], NULL, 1);
    node(&n[3], "body", 0); node(&n[4], "a", 3); node(&n[5], "a", 3);
    node(&n[6], "area", 3); node(&n[7], "div", 3); node(&n[8], "a", 3);
    n[0].first = 1; n[1].next = 3; n[1].first = 2; n[3].first = 4;
    n[4].next = 5; n[5].next = 6; n[6].next = 7; n[7].next = 8;
    sb_attr empty = {.name = "href", .value = ""};
    sb_attr target = {.name = "href", .value = "#target"};
    n[4].href = ""; n[4].attributes = &empty;
    n[6].href = n[7].href = "#target";
    n[6].attributes = n[7].attributes = &target;
    n[2].text = "*|*{color:#123456}"
                ":is(*|a:any-link,*|area:link){width:11px}"
                ":where(*|*:is(:link,:visited)){padding:3px}"
                "*|*:visited{height:12px}"
                "body > :not(:link):not(:visited){margin-left:4px}"
                "*|div:any-link{border:2px solid red}"
                "ns|a{background:red}";
    assert(!sb_style_document(&doc));
    assert(n[4].style.width == 11 && n[6].style.width == 11);
    assert(!n[5].style.width && !n[7].style.width && !n[8].style.width);
    assert(n[4].style.padding[0] == 3 && n[6].style.padding[0] == 3 &&
           !n[5].style.padding[0] && !n[7].style.padding[0]);
    assert(!n[4].style.height && !n[5].style.height && !n[6].style.height &&
           !n[7].style.height && !n[8].style.height);
    assert(!n[4].style.margin[3] && n[5].style.margin[3] == 4 &&
           !n[6].style.margin[3] && n[7].style.margin[3] == 4 && n[8].style.margin[3] == 4);
    assert(n[7].style.color == 0x123456 && !n[7].style.border && !n[4].style.has_background);
    sb_release(&doc.arena);
}
static void limits(sb_view *view) {
    sb_node n[5];
    sb_document doc = {.nodes = n, .count = 5};
    char css[512];
    doc.arena.view = view;
    node(&n[0], "html", 0); node(&n[1], "style", 0); node(&n[2], NULL, 1);
    node(&n[3], "body", 0); node(&n[4], "p", 3);
    n[0].first = 1; n[1].next = 3; n[1].first = 2; n[3].first = 4;
    n[2].text = css;
    size_t used = 0;
    for (int i = 0; i < 8; ++i) { memcpy(css + used, ":is(", 4); used += 4; }
    css[used++] = 'p';
    for (int i = 0; i < 8; ++i) css[used++] = ')';
    strcpy(css + used, "{width:9px}");
    assert(!sb_style_document(&doc) && n[4].style.width == 9);
    used = 0;
    for (int i = 0; i < 9; ++i) { memcpy(css + used, ":is(", 4); used += 4; }
    css[used++] = 'p';
    for (int i = 0; i < 9; ++i) css[used++] = ')';
    strcpy(css + used, "{width:9px}");
    assert(sb_style_document(&doc) == -1);
    assert(!strcmp(sb_view_error(view), "CSS selector complexity exceeded"));
    view->error = NULL;
    used = (size_t)snprintf(css, sizeof css, ":is(");
    for (int i = 0; i < 32; ++i) {
        if (i) css[used++] = ',';
        css[used++] = 'p';
    }
    strcpy(css + used, "){width:9px}");
    assert(!sb_style_document(&doc) && n[4].style.width == 9);
    css[used++] = ','; css[used++] = 'p';
    strcpy(css + used, "){width:9px}");
    assert(sb_style_document(&doc) == -1);
    assert(!strcmp(sb_view_error(view), "CSS selector complexity exceeded"));
    view->error = NULL;
    used = (size_t)snprintf(css, sizeof css, ":is(");
    for (int i = 0; i < 32; ++i) {
        if (i) css[used++] = ',';
        if (i < 31) { memcpy(css + used, "p.a", 3); used += 3; }
        else css[used++] = 'p';
    }
    strcpy(css + used, "){width:9px}");
    n[4].classes = "a";
    assert(!sb_style_document(&doc) && n[4].style.width == 9);
    memcpy(css + used, ".b", 2); used += 2;
    strcpy(css + used, "){width:9px}");
    assert(sb_style_document(&doc) == -1);
    assert(!strcmp(sb_view_error(view), "CSS selector complexity exceeded"));
    view->error = NULL;
    sb_release(&doc.arena);
}
int main(void) {
    sb_view view = {0};
    view.limits.rules = 100;
    view.limits.memory_bytes = 2 * 1024 * 1024;
    selectors(&view);
    links_and_namespaces(&view);
    limits(&view);
    puts("CSS logical selectors passed");
    return 0;
}
