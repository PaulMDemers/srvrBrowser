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

static void flow(sb_view *view, const char *id, int column, int reverse, int wrap, int wrap_reverse) {
    const sb_style *style = &view->doc.nodes[index_of(view, id)].style;
    if (style->flex_column != column || style->flex_reverse != reverse ||
        style->flex_wrap != wrap || style->wrap_reverse != wrap_reverse)
        fprintf(stderr, "%s: flow=%d/%d/%d/%d expected=%d/%d/%d/%d\n", id, style->flex_column,
                style->flex_reverse, style->flex_wrap, style->wrap_reverse, column, reverse, wrap, wrap_reverse);
    assert(style->flex_column == column && style->flex_reverse == reverse);
    assert(style->flex_wrap == wrap && style->wrap_reverse == wrap_reverse);
}

static const sb_command *fill(sb_view *view, const char *id) {
    size_t node = index_of(view, id);
    for (size_t i = 0; i < view->layout.count; ++i)
        if (view->layout.commands[i].node == node && view->layout.commands[i].op == SB_FILL)
            return &view->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}

static void geometry(sb_view *view, int column, int zoom) {
    assert(!sb_view_set_zoom(view, zoom * 100));
    assert(!sb_view_layout(view, 100 * zoom));
    const sb_command *a = fill(view, "a"), *b = fill(view, "b"), *c = fill(view, "c");
    assert(a->x == 0 && a->y == 0 && a->w == 20 * zoom && a->h == 10 * zoom);
    assert(b->x == (column ? 0 : 20) * zoom && b->y == (column ? 10 : 0) * zoom);
    assert(c->x == (column ? 20 : 0) * zoom && c->y == (column ? 0 : 10) * zoom);
    assert(b->w == 20 * zoom && b->h == 10 * zoom && c->w == 20 * zoom && c->h == 10 * zoom);
}

int main(void) {
    const char html[] = "<style>body{--flow:column-reverse wrap-reverse;--dir:column;--wrap:wrap}"
        "#varAfter{flex-direction:row;flex-wrap:nowrap;flex-flow:var(--flow)}"
        "#normalAfter{flex-flow:var(--flow);flex-direction:row;flex-wrap:nowrap}"
        "#important{flex-flow:var(--flow)!important;flex-direction:row;flex-wrap:nowrap}"
        "#partial{flex-direction:row!important;flex-flow:var(--flow)}"
        "#longhand{flex-direction:var(--dir);flex-wrap:var(--wrap)}"
        "#split{flex-flow:var(--dir) var(--wrap)}"
        "#single{flex-flow:var(--missing,wrap)}"
        "#badWide{flex-flow:column wrap;flex-flow:var(--missing,inherit wrap)}"
        "#invalid{flex-flow:column wrap;flex-flow:var(--missing)}"
        "#bad{--value:banana;flex-direction:column;flex-direction:var(--value);flex-wrap:wrap;flex-wrap:var(--value)}"
        "#malformed{flex-flow:column wrap;flex-flow:var(nope)}"
        "#parent{flex-flow:column-reverse wrap-reverse}#inherit{flex-flow:var(--missing,inherit)}"
        "</style><div id=varAfter></div><div id=normalAfter></div><div id=important></div><div id=partial></div>"
        "<div id=longhand></div><div id=split></div><div id=single></div><div id=badWide></div>"
        "<div id=invalid></div><div id=bad></div><div id=malformed></div>"
        "<div id=parent><div id=inherit></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    flow(view, "varAfter", 1, 1, 1, 1);
    flow(view, "normalAfter", 0, 0, 0, 0);
    flow(view, "important", 1, 1, 1, 1);
    flow(view, "partial", 0, 0, 1, 1);
    flow(view, "longhand", 1, 0, 1, 0);
    flow(view, "split", 1, 0, 1, 0);
    flow(view, "single", 0, 0, 1, 0);
    flow(view, "badWide", 0, 0, 0, 0);
    flow(view, "invalid", 0, 0, 0, 0);
    flow(view, "bad", 0, 0, 0, 0);
    flow(view, "malformed", 1, 0, 1, 0);
    flow(view, "inherit", 1, 1, 1, 1);
    sb_view_destroy(view);

    const char page[] = "<style>body{margin:0}.box{display:flex;width:40px;height:20px;"
        "align-content:flex-start;--flow:row wrap;flex-flow:var(--flow)}.wide{--flow:column wrap}"
        ".item{width:20px;height:10px;background:green}</style>"
        "<div id=box class=box><div id=a class=item></div><div id=b class=item></div><div id=c class=item></div></div>";
    view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 100));
    size_t box = index_of(view, "box");
    for (int zoom = 1; zoom <= 2; ++zoom) geometry(view, 0, zoom);
    assert(!sb_document_update(view, box, "box wide", NULL));
    for (int zoom = 1; zoom <= 2; ++zoom) geometry(view, 1, zoom);
    assert(!sb_document_update(view, box, "box", NULL));
    for (int zoom = 1; zoom <= 2; ++zoom) geometry(view, 0, zoom);
    sb_view_destroy(view);
    puts("custom property flex flow passed");
}
