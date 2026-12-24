#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}

static size_t index_of(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}

static void same(sb_view *view, const char *actual_id, const char *expected_id) {
    const sb_style *a = &view->doc.nodes[index_of(view, actual_id)].style;
    const sb_style *b = &view->doc.nodes[index_of(view, expected_id)].style;
    if (a->justify_content != b->justify_content || a->align_content != b->align_content ||
        a->align_items != b->align_items || a->align_self != b->align_self ||
        a->justify_items != b->justify_items || a->justify_self != b->justify_self)
        fprintf(stderr, "%s alignment differs from %s\n", actual_id, expected_id);
    assert(a->justify_content == b->justify_content && a->align_content == b->align_content);
    assert(a->align_items == b->align_items && a->align_self == b->align_self);
    assert(a->justify_items == b->justify_items && a->justify_self == b->justify_self);
}

static const sb_command *fill(sb_view *view, const char *id) {
    size_t node = index_of(view, id);
    for (size_t i = 0; i < view->layout.count; ++i)
        if (view->layout.commands[i].node == node && view->layout.commands[i].op == SB_FILL)
            return &view->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}

static void geometry(sb_view *view, int grid, int wide, int zoom) {
    assert(!sb_view_set_zoom(view, 100 * zoom));
    assert(!sb_view_layout(view, 100 * zoom));
    const sb_command *a = fill(view, "a"), *b = fill(view, "b");
    int ax = grid && wide ? 15 : 0;
    int ay = wide ? (grid ? 15 : 30) : 0;
    int bx = grid ? (wide ? 55 : 40) : wide ? 70 : 10;
    assert(a->x == ax * zoom && a->y == ay * zoom && a->w == 10 * zoom && a->h == 10 * zoom);
    assert(b->x == bx * zoom && b->y == ay * zoom && b->w == 10 * zoom && b->h == 10 * zoom);
}

int main(void) {
    const char html[] = "<style>body{--j:space-between;--ac:space-around;--ai:end;--as:center;--ji:start;--js:end}"
        "#reference{justify-content:space-between;align-content:space-around;align-items:end;align-self:center;justify-items:start;justify-self:end}"
        "#vars{justify-content:var(--j);align-content:var(--ac);align-items:var(--ai);align-self:var(--as);justify-items:var(--ji);justify-self:var(--js)}"
        "#placeRef{place-items:center end;place-self:start center;place-content:space-between center}"
        "#places{place-items:var(--missing,center end);place-self:var(--missing,start center);place-content:var(--missing,space-between center)}"
        "#before{align-items:flex-end;place-items:var(--missing,center)}#beforeRef{place-items:center}"
        "#after{place-items:var(--missing,center);align-items:flex-end}#afterRef{place-items:center;align-items:flex-end}"
        "#important{place-items:var(--missing,center)!important;align-items:flex-end}"
        "#partial{align-items:flex-end!important;place-items:var(--missing,center)}"
        "#invalid{justify-content:center;justify-content:var(--missing);align-items:end;align-items:var(--missing)}"
        "#resetAll{justify-content:var(--missing);align-content:var(--missing);align-items:var(--missing);"
        "align-self:var(--missing);justify-items:var(--missing);justify-self:var(--missing)}"
        "#badPlace{place-items:center;place-items:var(--missing,inherit center)}"
        "#badContent{place-items:center;place-self:center;place-content:center;"
        "place-items:var(--missing);place-self:var(--missing);place-content:var(--missing)}"
        "#malformed{place-items:center;place-items:var(nope)}"
        "#parent{place-items:center end;place-self:start center;place-content:space-between center}"
        "#inherit{place-items:var(--x,inherit);place-self:var(--x,inherit);place-content:var(--x,inherit)}"
        "</style><div id=reference></div><div id=vars></div><div id=placeRef></div><div id=places></div>"
        "<div id=before></div><div id=beforeRef></div><div id=after></div><div id=afterRef></div>"
        "<div id=important></div><div id=partial></div><div id=invalid></div><div id=badPlace></div>"
        "<div id=resetAll></div><div id=badContent></div><div id=malformed></div><div id=empty></div>"
        "<div id=parent><div id=inherit></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    same(view, "vars", "reference");
    same(view, "places", "placeRef");
    same(view, "before", "beforeRef");
    same(view, "after", "afterRef");
    same(view, "important", "beforeRef");
    same(view, "partial", "afterRef");
    same(view, "invalid", "empty");
    same(view, "resetAll", "empty");
    same(view, "badPlace", "empty");
    same(view, "badContent", "empty");
    same(view, "malformed", "beforeRef");
    same(view, "inherit", "placeRef");
    sb_view_destroy(view);

    for (int grid = 0; grid <= 1; ++grid) {
        char page[1024];
        int n = snprintf(page, sizeof page,
            "<style>body{margin:0}.box{%s}.wide{%s}.item{width:10px;height:10px;background:green}</style>"
            "<div id=box class=box><div id=a class=item></div><div id=b class=item></div></div>",
            grid ? "display:grid;grid-template-columns:40px 40px;grid-template-rows:40px;--p:start;place-items:var(--p)"
                 : "display:flex;width:80px;height:40px;--j:flex-start;--a:flex-start;justify-content:var(--j);align-items:var(--a)",
            grid ? "--p:center" : "--j:space-between;--a:flex-end");
        assert(n > 0 && (size_t)n < sizeof page);
        view = sb_view_create(measure, NULL, NULL);
        assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 100));
        size_t box = index_of(view, "box");
        for (int zoom = 1; zoom <= 2; ++zoom) geometry(view, grid, 0, zoom);
        assert(!sb_document_update(view, box, "box wide", NULL));
        for (int zoom = 1; zoom <= 2; ++zoom) geometry(view, grid, 1, zoom);
        assert(!sb_document_update(view, box, "box", NULL));
        for (int zoom = 1; zoom <= 2; ++zoom) geometry(view, grid, 0, zoom);
        sb_view_destroy(view);
    }
    puts("custom property alignment passed");
}
