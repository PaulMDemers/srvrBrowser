#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static size_t idx(sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    assert(!"missing node");
    return 0;
}
static void flow(sb_view *v, const char *id, int column, int dense) {
    sb_style *s = &v->doc.nodes[idx(v, id)].style;
    if (s->grid_column_flow != column || s->grid_dense != dense)
        fprintf(stderr, "%s got %d/%d expected %d/%d\n", id, s->grid_column_flow, s->grid_dense, column,
                dense);
    assert(s->grid_column_flow == column && s->grid_dense == dense);
}
static const sb_command *fill(sb_view *v, const char *id) {
    size_t n = idx(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL)
            return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void geometry(sb_view *v, int dense, int zoom) {
    assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, 100 * zoom));
    const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c");
    assert(a->x == 20 * zoom && a->y == 0 && a->w == 10 * zoom && a->h == 10 * zoom);
    assert(b->x == 0 && b->y == (dense ? 0 : 10) * zoom && b->w == 10 * zoom && b->h == 10 * zoom);
    assert(c->x == 10 * zoom && c->y == (dense ? 0 : 10) * zoom && c->w == 10 * zoom && c->h == 10 * zoom);
}
static void axes(sb_view *v, int column, int zoom) {
    assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, 100 * zoom));
    const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c"), *d = fill(v, "d");
    assert(a->x == 0 && a->y == 0 && b->x == (column ? 0 : 10) * zoom && b->y == (column ? 10 : 0) * zoom &&
           c->x == (column ? 10 : 0) * zoom && c->y == (column ? 0 : 10) * zoom && d->x == 10 * zoom &&
           d->y == 10 * zoom);
}

int main(void) {
    const char html[] =
        "<style>body{--flow:column dense}"
        "#varAfter{grid-auto-flow:row;grid-auto-flow:var(--flow)}#normalAfter{grid-auto-flow:var(--flow);grid-auto-flow:row}"
        "#important{grid-auto-flow:var(--flow)!important;grid-auto-flow:row}#invalid{grid-auto-flow:column;grid-auto-flow:var(--missing)}"
        "#importantFixed{grid-auto-flow:row!important;grid-auto-flow:var(--flow)}"
        "#gridAfter{grid-auto-flow:var(--flow);grid:10px/10px}#gridBefore{grid:10px/10px;grid-auto-flow:var(--flow)}"
        "#split{--direction:column;--packing:dense;grid-auto-flow:var(--direction) var(--packing)}"
        "#badValue{--x:red;grid-auto-flow:column;grid-auto-flow:var(--x)}#malformed{grid-auto-flow:column;grid-auto-flow:var(nope)}"
        "#fallback{grid-auto-flow:var(--missing,column dense)}#initial{grid-auto-flow:column;grid-auto-flow:var(--missing,initial)}"
        "#parent{grid-auto-flow:column dense}#inherit{grid-auto-flow:var(--missing,inherit)}"
        "</style><div id=varAfter></div><div id=normalAfter></div><div id=important></div><div id=importantFixed></div>"
        "<div id=gridAfter></div><div id=gridBefore></div><div id=split></div><div id=invalid></div>"
        "<div id=badValue></div><div id=malformed></div><div id=fallback></div><div id=initial></div><div id=parent><div id=inherit></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    flow(v, "varAfter", 1, 1);
    flow(v, "normalAfter", 0, 0);
    flow(v, "important", 1, 1);
    flow(v, "invalid", 0, 0);
    flow(v, "badValue", 0, 0);
    flow(v, "importantFixed", 0, 0);
    flow(v, "gridAfter", 0, 0);
    flow(v, "gridBefore", 1, 1);
    flow(v, "split", 1, 1);
    flow(v, "malformed", 1, 0);
    flow(v, "fallback", 1, 1);
    flow(v, "initial", 0, 0);
    flow(v, "inherit", 1, 1);
    sb_view_destroy(v);
    const char page[] =
        "<style>body{margin:0}.grid{display:grid;grid-template-columns:repeat(3,10px);grid-auto-rows:10px;--flow:row;"
        "grid-auto-flow:var(--flow)}.dense{--flow:row dense}.item{background:green}.locked{grid-column:3}"
        "</style><div id=grid class=grid><div id=a class='item locked'></div><div id=b class=item></div><div id=c class=item></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 100));
    size_t grid = idx(v, "grid");
    for (int z = 1; z <= 2; ++z)
        geometry(v, 0, z);
    assert(!sb_document_update(v, grid, "grid dense", NULL));
    for (int z = 1; z <= 2; ++z)
        geometry(v, 1, z);
    assert(!sb_document_update(v, grid, "grid", NULL));
    for (int z = 1; z <= 2; ++z)
        geometry(v, 0, z);
    sb_view_destroy(v);
    const char axisPage[] =
        "<style>body{margin:0}.grid{display:grid;grid-template-columns:repeat(2,10px);grid-template-rows:repeat(2,10px);"
        "--flow:row;grid-auto-flow:var(--flow)}.wide{--flow:column}.item{background:green}</style>"
        "<div id=grid class=grid><div id=a class=item></div><div id=b class=item></div><div id=c class=item></div><div id=d class=item></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, axisPage, strlen(axisPage)) && !sb_view_layout(v, 100));
    grid = idx(v, "grid");
    for (int z = 1; z <= 2; ++z)
        axes(v, 0, z);
    assert(!sb_document_update(v, grid, "grid wide", NULL));
    for (int z = 1; z <= 2; ++z)
        axes(v, 1, z);
    assert(!sb_document_update(v, grid, "grid", NULL));
    for (int z = 1; z <= 2; ++z)
        axes(v, 0, z);
    sb_view_destroy(v);
    puts("custom property grid auto flow passed");
}
