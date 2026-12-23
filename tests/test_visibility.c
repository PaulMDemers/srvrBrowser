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
int main(void) {
    sb_view view = {0};
    view.limits = sb_default_limits();
    sb_node n[10];
    sb_document doc = {.nodes = n, .count = 10};
    doc.arena.view = &view;
    node(&n[0], "html", 0); node(&n[1], "body", 0); node(&n[2], "style", 0);
    node(&n[3], NULL, 2); node(&n[4], "div", 1); node(&n[5], NULL, 4);
    node(&n[6], "span", 4); node(&n[7], NULL, 6); node(&n[8], "span", 6);
    node(&n[9], NULL, 8);
    n[0].first = 1; n[1].next = 2; n[2].first = 3;
    n[1].first = 4; n[4].first = 5; n[5].next = 6; n[6].first = 7;
    n[7].next = 8; n[8].first = 9;
    n[5].text = "hidden text"; n[7].text = "shown text"; n[9].text = "nested";
    n[6].classes = "show"; n[6].id = "forced";
    n[0].inline_css = "visibility:inherit";
    assert(!sb_style_document(&doc));
    for (int i = 0; i < 10; ++i) assert(!n[i].style.invisible);

    n[3].text = "body{visibility:hidden}.show{visibility:visible}"
                "#forced{visibility:hidden !important}";
    n[6].inline_css = "visibility:visible";
    assert(!sb_style_document(&doc));
    assert(n[1].style.invisible && n[4].style.invisible && n[5].style.invisible);
    assert(n[6].style.invisible && n[7].style.invisible && n[8].style.invisible && n[9].style.invisible);
    n[6].inline_css = "visibility:visible !important;visibility:bogus !important";
    assert(!sb_style_document(&doc));
    assert(!n[6].style.invisible && !n[7].style.invisible && !n[8].style.invisible && !n[9].style.invisible);
    assert(n[4].style.invisible && n[5].style.invisible);

    n[8].inline_css = "visibility:hidden;visibility:initial";
    assert(!sb_style_document(&doc) && !n[8].style.invisible && !n[9].style.invisible);
    n[8].inline_css = "visibility:hidden;visibility:unset";
    assert(!sb_style_document(&doc) && !n[8].style.invisible && !n[9].style.invisible);
    n[6].inline_css = "visibility:initial !important";
    n[8].inline_css = "visibility:inherit";
    assert(!sb_style_document(&doc) && !n[6].style.invisible && !n[8].style.invisible);
    n[6].inline_css = "visibility:hidden !important";
    n[8].inline_css = "visibility:initial;visibility:unset";
    assert(!sb_style_document(&doc) && n[8].style.invisible && n[9].style.invisible);
    n[8].inline_css = "visibility:visible;visibility:inherit";
    assert(!sb_style_document(&doc) && n[8].style.invisible && n[9].style.invisible);

    n[3].text = "body{visibility:hidden}@media (max-width:400px){div{visibility:visible}}";
    n[6].inline_css = n[8].inline_css = "";
    assert(!sb_style_for_viewport(&doc, 600, 100));
    assert(n[4].style.invisible && n[5].style.invisible && n[9].style.invisible);
    assert(!sb_style_for_viewport(&doc, 400, 100));
    assert(!n[4].style.invisible && !n[5].style.invisible && !n[9].style.invisible);
    sb_release(&doc.arena);
    puts("CSS visibility cascade passed");
    return 0;
}
