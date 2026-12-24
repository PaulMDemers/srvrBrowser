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
        "<style>body{--cs:2;--ce:span 2;--rs:-2;--re:-1}"
        "#reference{grid-column-start:2;grid-column-end:span 2;grid-row-start:-2;grid-row-end:-1}"
        "#fixed{grid-column-start:3;grid-column-end:4;grid-row-start:1;grid-row-end:2}"
        "#varAfter{grid-column-start:3;grid-column-start:var(--cs);grid-column-end:4;grid-column-end:var(--ce);"
        "grid-row-start:1;grid-row-start:var(--rs);grid-row-end:2;grid-row-end:var(--re)}"
        "#normalAfter{grid-column-start:var(--cs);grid-column-start:3;grid-column-end:var(--ce);grid-column-end:4;"
        "grid-row-start:var(--rs);grid-row-start:1;grid-row-end:var(--re);grid-row-end:2}"
        "#important{grid-column-start:var(--cs)!important;grid-column-start:3;grid-column-end:var(--ce)!important;grid-column-end:4;"
        "grid-row-start:var(--rs)!important;grid-row-start:1;grid-row-end:var(--re)!important;grid-row-end:2}"
        "#shorthandAfter{grid-column-start:var(--cs);grid-column-end:var(--ce);grid-row-start:var(--rs);grid-row-end:var(--re);grid-column:3/4;grid-row:1/2}"
        "#shorthandBefore{grid-column:3/4;grid-row:1/2;grid-column-start:var(--cs);grid-column-end:var(--ce);grid-row-start:var(--rs);grid-row-end:var(--re)}"
        "#invalid{grid-column-start:3;grid-column-start:var(--missing);grid-row-start:3;grid-row-start:var(--missing)}"
        "#invalidNegative{grid-column-start:-3;grid-column-start:var(--missing);grid-row-start:-3;grid-row-start:var(--missing)}"
        "#spanReference{grid-column-start:span 2}#negToSpan{grid-column-start:-2;grid-column-start:var(--missing,span 2)}"
        "#negReference{grid-column-start:-2}#spanToNeg{grid-column-start:span 2;grid-column-start:var(--missing,-2)}"
        "#badValue{--bad:0;grid-column-start:3;grid-column-start:var(--bad);grid-row-start:3;grid-row-start:var(--bad)}"
        "#malformed{grid-column-start:3;grid-column-start:var(nope);grid-column-end:4;grid-row-start:1;grid-row-end:2}"
        "#fallback{grid-column-start:var(--missing,2);grid-column-end:var(--missing,span 2);grid-row-start:var(--missing,-2);grid-row-end:var(--missing,-1)}"
        "#parent{grid-column-start:2;grid-column-end:span 2;grid-row-start:-2;grid-row-end:-1}"
        "#inherit{grid-column-start:var(--x,inherit);grid-column-end:var(--x,inherit);grid-row-start:var(--x,inherit);grid-row-end:var(--x,inherit)}"
        "</style><div id=reference></div><div id=fixed></div><div id=varAfter></div><div id=normalAfter></div>"
        "<div id=important></div><div id=shorthandAfter></div><div id=shorthandBefore></div>"
        "<div id=invalid></div><div id=invalidNegative></div><div id=badValue></div><div id=empty></div><div id=malformed></div>"
        "<div id=spanReference></div><div id=negToSpan></div><div id=negReference></div><div id=spanToNeg></div>"
        "<div id=fallback></div><div id=parent><div id=inherit></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    same(v, "varAfter", "reference");
    same(v, "normalAfter", "fixed");
    same(v, "important", "reference");
    same(v, "shorthandAfter", "fixed");
    same(v, "shorthandBefore", "reference");
    same(v, "invalid", "empty");
    same(v, "invalidNegative", "empty");
    same(v, "badValue", "empty");
    same(v, "negToSpan", "spanReference");
    same(v, "spanToNeg", "negReference");
    same(v, "malformed", "fixed");
    same(v, "fallback", "reference");
    same(v, "inherit", "reference");
    sb_view_destroy(v);
    const char page[] =
        "<style>body{margin:0}.grid{display:grid;grid-template-columns:repeat(4,20px);grid-template-rows:repeat(4,20px)}"
        ".item{--cs:2;--ce:span 2;--rs:-2;--re:-1;grid-column-start:var(--cs);grid-column-end:var(--ce);"
        "grid-row-start:var(--rs);grid-row-end:var(--re);background:green}.wide{--cs:1;--ce:span 3;--rs:2;--re:span 2}"
        "</style><div class=grid><div id=item class=item></div></div>";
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
    puts("custom property grid line longhands passed");
}
