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
static void same(sb_view *v, const char *a, const char *b) {
    sb_style *x = &v->doc.nodes[idx(v, a)].style, *y = &v->doc.nodes[idx(v, b)].style;
    if (x->grid_row_start != y->grid_row_start || x->grid_row_end != y->grid_row_end ||
        x->grid_column_start != y->grid_column_start || x->grid_column_end != y->grid_column_end ||
        x->grid_negative != y->grid_negative)
        fprintf(stderr, "%s lines %d/%d/%d/%d neg %u expected %d/%d/%d/%d neg %u\n", a, x->grid_row_start,
                x->grid_row_end, x->grid_column_start, x->grid_column_end, x->grid_negative,
                y->grid_row_start, y->grid_row_end, y->grid_column_start, y->grid_column_end,
                y->grid_negative);
    assert(x->grid_row_start == y->grid_row_start && x->grid_row_end == y->grid_row_end &&
           x->grid_column_start == y->grid_column_start && x->grid_column_end == y->grid_column_end &&
           x->grid_negative == y->grid_negative);
}
static const sb_command *fill(sb_view *v, const char *id) {
    size_t n = idx(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL)
            return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void geometry(sb_view *v, int wide, int zoom) {
    assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, 100 * zoom));
    const sb_command *c = fill(v, "item");
    assert(c->x == (wide ? 0 : 20) * zoom && c->y == (wide ? 20 : 60) * zoom &&
           c->w == (wide ? 60 : 40) * zoom && c->h == (wide ? 40 : 20) * zoom);
}
int main(void) {
    const char html[] =
        "<style>body{--area:-2 / 2 / -1 / span 2;--a:-2;--b:2;--c:-1;--d:span 2}"
        "#reference{grid-area:-2 / 2 / -1 / span 2}#fixed{grid-area:1 / 3 / 2 / 4}"
        "#mixed{grid-area:3 / 2 / -1 / span 2}#negMixed{grid-area:-3 / 2 / -1 / span 2}"
        "#varAfter{grid-area:1/3/2/4;grid-area:var(--area)}#normalAfter{grid-area:var(--area);grid-area:1/3/2/4}"
        "#longAfter{grid-area:var(--area);grid-row-start:3}#important{grid-area:var(--area)!important;grid-row-start:3}"
        "#partImportant{grid-row-start:-3!important;grid-area:var(--area)}"
        "#invalid{grid-area:1/3/2/4;grid-area:var(--missing)}#badValue{--bad:0/2/3/4;grid-area:1/3/2/4;grid-area:var(--bad)}"
        "#badWide{grid-area:1/3/2/4;grid-area:var(--missing,inherit / 2)}"
        "#overlong{grid-area:1/3/2/4;grid-area:var(--missing,1/2/3/4/5)}"
        "#malformed{grid-area:1/3/2/4;grid-area:var(nope)}#fallback{grid-area:var(--missing,-2 / 2 / -1 / span 2)}"
        "#split{grid-area:var(--a)/var(--b)/var(--c)/var(--d)}#rowAfter{grid-area:var(--area);grid-row:1/2}"
        "#rowVarAfter{grid-area:var(--area);grid-row:var(--missing,1 / 2)}"
        "#areaAfterRow{grid-row:var(--missing,1 / 2);grid-area:var(--area)}"
        "#rowRef{grid-area:1 / 2 / 2 / span 2}#single{grid-area:var(--missing,span 2)}#singleRef{grid-area:span 2}"
        "#parent{grid-area:-2 / 2 / -1 / span 2}#inherit{grid-area:var(--x,inherit)}"
        "</style><div id=reference></div><div id=fixed></div><div id=mixed></div><div id=negMixed></div>"
        "<div id=varAfter></div><div id=normalAfter></div><div id=longAfter></div><div id=important></div><div id=partImportant></div>"
        "<div id=invalid></div><div id=badValue></div><div id=badWide></div><div id=overlong></div><div id=empty></div><div id=malformed></div><div id=fallback></div><div id=split></div>"
        "<div id=rowAfter></div><div id=rowVarAfter></div><div id=areaAfterRow></div><div id=rowRef></div><div id=single></div><div id=singleRef></div><div id=parent><div id=inherit></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    same(v, "varAfter", "reference");
    same(v, "normalAfter", "fixed");
    same(v, "longAfter", "mixed");
    same(v, "important", "reference");
    same(v, "partImportant", "negMixed");
    same(v, "invalid", "empty");
    same(v, "badValue", "empty");
    same(v, "badWide", "empty");
    same(v, "overlong", "empty");
    same(v, "malformed", "fixed");
    same(v, "fallback", "reference");
    same(v, "split", "reference");
    same(v, "rowAfter", "rowRef");
    same(v, "rowVarAfter", "rowRef");
    same(v, "areaAfterRow", "reference");
    same(v, "single", "singleRef");
    same(v, "inherit", "reference");
    sb_view_destroy(v);
    const char page[] =
        "<style>body{margin:0}.grid{display:grid;grid-template-columns:repeat(4,20px);grid-template-rows:repeat(4,20px)}"
        ".item{--area:-2 / 2 / -1 / span 2;grid-area:var(--area);background:green}"
        ".wide{--area:2 / 1 / span 2 / span 3}</style><div class=grid><div id=item class=item></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 100));
    size_t item = idx(v, "item");
    for (int z = 1; z <= 2; ++z)
        geometry(v, 0, z);
    assert(!sb_document_update(v, item, "item wide", NULL));
    for (int z = 1; z <= 2; ++z)
        geometry(v, 1, z);
    assert(!sb_document_update(v, item, "item", NULL));
    for (int z = 1; z <= 2; ++z)
        geometry(v, 0, z);
    sb_view_destroy(v);
    puts("custom property grid area passed");
}
