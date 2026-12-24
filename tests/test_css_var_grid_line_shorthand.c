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
        "<style>body{--c:2 / span 2;--r:-2 / -1;--cs:2;--ce:span 2;--rs:-2;--re:-1}"
        "#reference{grid-column:2 / span 2;grid-row:-2 / -1}#fixed{grid-column:3 / 4;grid-row:1 / 2}"
        "#mixed{grid-column:3 / span 2;grid-row:-2 / -1}#negMixed{grid-column:-3 / span 2;grid-row:-2 / -1}"
        "#varAfter{grid-column:3/4;grid-row:1/2;grid-column:var(--c);grid-row:var(--r)}"
        "#normalAfter{grid-column:var(--c);grid-row:var(--r);grid-column:3/4;grid-row:1/2}"
        "#longAfter{grid-column:var(--c);grid-row:var(--r);grid-column-start:3}"
        "#important{grid-column:var(--c)!important;grid-row:var(--r)!important;grid-column-start:3;grid-row:1/2}"
        "#partImportant{grid-column-start:-3!important;grid-column:var(--c);grid-row:var(--r)}"
        "#areaAfter{grid-column:var(--c);grid-row:var(--r);grid-area:1/3/2/4}"
        "#areaBefore{grid-area:1/3/2/4;grid-column:var(--c);grid-row:var(--r)}"
        "#invalid{grid-column:3/4;grid-row:1/2;grid-column:var(--missing);grid-row:var(--missing)}"
        "#badValue{--c:0 / 3;--r:span -2;grid-column:3/4;grid-row:1/2;grid-column:var(--c);grid-row:var(--r)}"
        "#badWide{grid-column:3/4;grid-row:1/2;grid-column:var(--missing,inherit / 2);grid-row:var(--missing,initial / 2)}"
        "#reset{grid-column:var(--missing,unset);grid-row:var(--missing,initial)}"
        "#malformed{grid-column:3/4;grid-row:1/2;grid-column:var(nope);grid-row:var(nope)}"
        "#fallback{grid-column:var(--missing,2 / span 2);grid-row:var(--missing,-2 / -1)}"
        "#split{grid-column:var(--cs) / var(--ce);grid-row:var(--rs) / var(--re)}"
        "#single{grid-row:var(--missing,span 2)}#singleRef{grid-row:span 2}"
        "#parent{grid-column:2 / span 2;grid-row:-2 / -1}#inherit{grid-column:var(--x,inherit);grid-row:var(--x,inherit)}"
        "</style><div id=reference></div><div id=fixed></div><div id=mixed></div><div id=negMixed></div>"
        "<div id=varAfter></div><div id=normalAfter></div><div id=longAfter></div><div id=important></div><div id=partImportant></div>"
        "<div id=areaAfter></div><div id=areaBefore></div><div id=invalid></div><div id=badValue></div><div id=badWide></div><div id=reset></div>"
        "<div id=empty></div><div id=malformed></div><div id=fallback></div><div id=split></div>"
        "<div id=single></div><div id=singleRef></div><div id=parent><div id=inherit></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    same(v, "varAfter", "reference");
    same(v, "normalAfter", "fixed");
    same(v, "longAfter", "mixed");
    same(v, "important", "reference");
    same(v, "partImportant", "negMixed");
    same(v, "areaAfter", "fixed");
    same(v, "areaBefore", "reference");
    same(v, "invalid", "empty");
    same(v, "badValue", "empty");
    same(v, "badWide", "empty");
    same(v, "reset", "empty");
    same(v, "malformed", "fixed");
    same(v, "fallback", "reference");
    same(v, "split", "reference");
    same(v, "single", "singleRef");
    same(v, "inherit", "reference");
    sb_view_destroy(v);
    const char page[] =
        "<style>body{margin:0}.grid{display:grid;grid-template-columns:repeat(4,20px);grid-template-rows:repeat(4,20px)}"
        ".item{--c:2 / span 2;--r:-2 / -1;grid-column:var(--c);grid-row:var(--r);background:green}"
        ".wide{--c:1 / span 3;--r:2 / span 2}</style><div class=grid><div id=item class=item></div></div>";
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
    puts("custom property grid line shorthands passed");
}
