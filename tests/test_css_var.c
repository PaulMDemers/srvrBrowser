#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static void color(sb_view *view, const char *id, uint32_t expected) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) {
            uint32_t actual = view->doc.nodes[i].style.color;
            if (actual != expected)
                fprintf(stderr, "%s: got #%06x expected #%06x\n", id, actual, expected);
            assert(actual == expected);
            return;
        }
    assert(!"missing node");
}
static void bounded_declarations(void) {
    char html[4096];
    size_t used = (size_t)snprintf(html, sizeof html, "<style>div{");
    for (int i = 0; i < 65; ++i) {
        int n = snprintf(html + used, sizeof html - used, "--p%d:red;", i);
        assert(n > 0 && (size_t)n < sizeof html - used);
        used += (size_t)n;
    }
    int n = snprintf(html + used, sizeof html - used, "}</style><div></div>");
    assert(n > 0 && (size_t)n < sizeof html - used);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view);
    int loaded = sb_view_load_html(view, html, strlen(html));
    if (!loaded)
        loaded = sb_view_layout(view, 320);
    assert(loaded && !strcmp(sb_view_error(view), "CSS custom property limit exceeded"));
    sb_view_destroy(view);
}
int main(void) {
    const char html[] =
        "<style>body{--tone:red}.sample{color:var(--tone)}"
        "#override{--tone:blue}#fallback{color:var(--missing,green)}"
        "#cycle{--a:var(--b);--b:var(--a);color:var(--a,purple)}"
        "#parent{--source:red;--derived:var(--source)}#child{--source:blue;color:var(--derived)}"
        "#importance{--x:red!important;--x:blue;color:var(--x)}"
        "#case{--x:red;--X:blue;color:var(--X)}"
        "#invalid{color:blue;color:var(--absent)}"
        "#invalidValue{color:blue;--x:10px;color:var(--x)}"
        "#nested{color:var(--absent,var(--alsoabsent,green))}"
        "#fallbackCycle{--good:red;--a:var(--good,var(--a));color:var(--a,purple)}"
        "#overlap{--a:var(--b,var(--c));--b:var(--a);--c:var(--b);color:var(--c,purple)}"
        "#upper{--x:red;color:VAR(--x)}#boundary{--x:r;color:var(--x)ed}"
        "#rgbBoundary{--x:1;color:rgb(var(--x)0,0,0)}"
        "#repeated{--n:1;color:rgb(var(--n),var(--n),var(--n))}"
        "#badSyntax{color:blue;color:var(nope)}"
        "#notVar{color:blue;color:xvar(--missing)}"
        "#badCustom{--x:red;--x:var(nope);color:var(--x)}"
        "#sibling1{--tone:blue}#reset{--tone:initial;color:var(--tone,green)}"
        ".active{--tone:blue}"
        "</style><div id=inherit class=sample></div><div id=override class=sample></div>"
        "<div id=fallback></div><div id=cycle></div><div id=parent><div id=child></div></div>"
        "<div id=importance style='--x:blue'></div><div id=case></div><div id=invalid></div>"
        "<div id=upper></div><div id=boundary></div><div id=rgbBoundary></div><div id=repeated></div>"
        "<div id=overlap></div>"
        "<div id=badSyntax></div><div id=badCustom></div><div id=notVar></div>"
        "<div id=invalidValue></div><div id=nested></div><div id=fallbackCycle></div>"
        "<div id=sibling1><div id=siblingChild1 class=sample></div></div>"
        "<div id=sibling2><div id=siblingChild2 class=sample></div></div>"
        "<div id=reset></div><div id=mutate class=sample></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    color(view, "inherit", 0xff0000);
    color(view, "override", 0x0000ff);
    color(view, "fallback", 0x008000);
    color(view, "cycle", 0x800080);
    color(view, "child", 0xff0000);
    color(view, "importance", 0xff0000);
    color(view, "case", 0x0000ff);
    color(view, "invalid", 0);
    color(view, "invalidValue", 0);
    color(view, "nested", 0x008000);
    color(view, "upper", 0xff0000);
    color(view, "boundary", 0);
    color(view, "rgbBoundary", 0);
    color(view, "repeated", 0x010101);
    color(view, "overlap", 0x800080);
    color(view, "badSyntax", 0x0000ff);
    color(view, "badCustom", 0xff0000);
    color(view, "notVar", 0x0000ff);
    color(view, "fallbackCycle", 0xff0000);
    color(view, "siblingChild1", 0x0000ff);
    color(view, "siblingChild2", 0xff0000);
    color(view, "reset", 0x008000);
    size_t mutate = 0;
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, "mutate"))
            mutate = i;
    assert(mutate && !sb_document_update(view, mutate, "sample active", NULL));
    color(view, "mutate", 0x0000ff);
    assert(!sb_document_update(view, mutate, "sample", NULL));
    color(view, "mutate", 0xff0000);
    size_t memory = view->used;
    sb_style_budget budget = {.remaining = 0, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_document_update(view, mutate, "sample active", NULL) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded") && view->used == memory);
    color(view, "mutate", 0xff0000);
    assert(!strcmp(view->doc.nodes[mutate].classes, "sample"));
    view->style_budget = NULL;
    assert(!sb_document_update(view, mutate, "sample active", NULL));
    color(view, "mutate", 0x0000ff);
    sb_view_destroy(view);
    bounded_declarations();
    puts("CSS custom properties passed");
}
