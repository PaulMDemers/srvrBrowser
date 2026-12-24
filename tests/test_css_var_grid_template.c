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
    if (x->grid_count != y->grid_count || x->grid_row_count != y->grid_row_count)
        fprintf(stderr, "%s counts %d/%d, %s expected %d/%d\n", a, x->grid_count, x->grid_row_count, b,
                y->grid_count, y->grid_row_count);
    assert(x->grid_count == y->grid_count && x->grid_row_count == y->grid_row_count);
    if (memcmp(x->grid_columns, y->grid_columns, sizeof x->grid_columns))
        fprintf(stderr, "%s columns %d/%d vs %s %d/%d\n", a, x->grid_columns[0], x->grid_columns[1], b,
                y->grid_columns[0], y->grid_columns[1]);
    assert(!memcmp(x->grid_columns, y->grid_columns, sizeof x->grid_columns));
    assert(!memcmp(x->grid_column_min, y->grid_column_min, sizeof x->grid_column_min));
    assert(!memcmp(x->grid_rows, y->grid_rows, sizeof x->grid_rows));
    assert(!memcmp(x->grid_row_min, y->grid_row_min, sizeof x->grid_row_min));
}
static const sb_command *fill(sb_view *v, const char *id) {
    size_t node = idx(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_FILL)
            return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void geometry(sb_view *v, int wide, int zoom) {
    assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, 120 * zoom));
    const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c");
    int x = wide ? 80 : 40, h = wide ? 20 : 10;
    assert(a->x == 0 && a->y == 0 && a->w == x * zoom && a->h == h * zoom);
    assert(b->x == x * zoom && b->y == 0 && b->w == (120 - x) * zoom && b->h == h * zoom);
    assert(c->x == 0 && c->y == h * zoom && c->w == x * zoom && c->h == (30 - h) * zoom);
}
int main(void) {
    const char html[] =
        "<style>body{--spec:10px 20px / 1fr 2fr}"
        "#reference{grid-template:10px 20px / 1fr 2fr}#fixed{grid-template:30px 40px / 10px 20px}"
        "#mixed{grid-template:10px 20px / 10px 20px}"
        "#mixedRows{grid-template:30px 40px / 1fr 2fr}"
        "#varAfter{grid-template:30px 40px / 10px 20px;grid-template:var(--spec)}"
        "#normalAfter{grid-template:var(--spec);grid-template-columns:10px 20px}"
        "#important{grid-template:var(--spec)!important;grid-template-columns:10px 20px}"
        "#fixedImportant{grid-template-columns:10px 20px!important;grid-template:var(--spec)}"
        "#rowImportant{grid-template-rows:30px 40px!important;grid-template:var(--spec)}"
        "#invalid{grid-template:30px 40px / 10px 20px;grid-template:var(--missing)}"
        "#badValue{--x:red;grid-template:30px 40px / 10px 20px;grid-template:var(--x)}"
        "#badPart{--x:red;grid-template:30px 40px / 10px 20px;grid-template:var(--x) / 10px}"
        "#malformed{grid-template:30px 40px / 10px 20px;grid-template:var(nope)}"
        "#initial{grid-template:var(--missing,initial)}#none{grid-template:var(--missing,none)}"
        "#fallback{grid-template:var(--missing,10px 20px / 1fr 2fr)}"
        "#split{--r:10px 20px;--c:1fr 2fr;grid-template:var(--r) / var(--c)}"
        "#auto{grid-auto-rows:3px;grid-auto-columns:4px;grid-template:var(--spec)}"
        "#parent{grid-template:30px 40px / 10px 20px}#inherit{grid-template:var(--missing,inherit)}"
        "</style><div id=reference></div><div id=fixed></div><div id=mixed></div><div id=mixedRows></div><div id=varAfter></div>"
        "<div id=normalAfter></div><div id=important></div><div id=fixedImportant></div><div id=rowImportant></div><div id=invalid></div>"
        "<div id=badValue></div><div id=badPart></div><div id=malformed></div><div id=initial></div><div id=none></div><div id=empty></div>"
        "<div id=fallback></div><div id=split></div><div id=auto></div><div id=parent><div id=inherit></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 120));
    same(v, "varAfter", "reference");
    same(v, "normalAfter", "mixed");
    same(v, "important", "reference");
    same(v, "fixedImportant", "mixed");
    same(v, "rowImportant", "mixedRows");
    same(v, "invalid", "empty");
    same(v, "badValue", "empty");
    same(v, "badPart", "empty");
    same(v, "malformed", "fixed");
    same(v, "initial", "empty");
    same(v, "none", "empty");
    same(v, "fallback", "reference");
    same(v, "split", "reference");
    same(v, "inherit", "fixed");
    sb_style *autoStyle = &v->doc.nodes[idx(v, "auto")].style;
    assert(autoStyle->grid_auto_row_count == 1 && autoStyle->grid_auto_rows[0] == -3 &&
           autoStyle->grid_auto_column_count == 1 && autoStyle->grid_auto_columns[0] == -4);
    sb_view_destroy(v);
    const char page[] =
        "<style>body{margin:0;--spec:10px 20px / 1fr 2fr}.grid{display:grid;width:120px;height:30px;"
        "grid-template:var(--spec)}.wide{--spec:20px 10px / 2fr 1fr}.item{background:green}</style>"
        "<div id=grid class=grid><div class=item id=a></div><div class=item id=b></div><div class=item id=c></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 120));
    size_t grid = idx(v, "grid");
    for (int z = 1; z <= 2; ++z)
        geometry(v, 0, z);
    assert(!sb_document_update(v, grid, "grid wide", NULL));
    for (int z = 1; z <= 2; ++z)
        geometry(v, 1, z);
    assert(!sb_document_update(v, grid, "grid", NULL));
    for (int z = 1; z <= 2; ++z)
        geometry(v, 0, z);
    sb_view_destroy(v);
    puts("custom property grid template shorthand passed");
}
