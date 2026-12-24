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
        "<style>body{--cols:1fr 2fr;--rows:10px 20px}"
        "#reference{grid-template-columns:1fr 2fr;grid-template-rows:10px 20px}"
        "#fixed{grid-template-columns:10px 20px;grid-template-rows:30px 40px}"
        "#varAfter{grid-template-columns:10px 20px;grid-template-columns:var(--cols);grid-template-rows:30px 40px;grid-template-rows:var(--rows)}"
        "#normalAfter{grid-template-columns:var(--cols);grid-template-columns:10px 20px;grid-template-rows:var(--rows);grid-template-rows:30px 40px}"
        "#impVar{grid-template-columns:var(--cols)!important;grid-template-columns:10px 20px;grid-template-rows:var(--rows)!important;grid-template-rows:30px 40px}"
        "#impFixed{grid-template-columns:10px 20px!important;grid-template-columns:var(--cols);grid-template-rows:30px 40px!important;grid-template-rows:var(--rows)}"
        "#shorthandAfter{grid-template-columns:var(--cols);grid-template-rows:var(--rows);grid-template:30px 40px / 10px 20px}"
        "#shorthandBefore{grid-template:30px 40px / 10px 20px;grid-template-columns:var(--cols);grid-template-rows:var(--rows)}"
        "#shorthandImportant{grid-template:30px 40px / 10px 20px!important;grid-template-columns:var(--cols);grid-template-rows:var(--rows)}"
        "#invalid{grid-template-columns:10px 20px;grid-template-columns:var(--missing);grid-template-rows:10px;grid-template-rows:var(--missing)}"
        "#badValue{--x:red;grid-template-columns:10px;grid-template-columns:var(--x);grid-template-rows:10px;grid-template-rows:var(--x)}"
        "#initial{grid-template-columns:10px;grid-template-columns:var(--x,initial);grid-template-rows:10px;grid-template-rows:var(--x,unset)}"
        "#none{grid-template-columns:var(--x,none);grid-template-rows:var(--x,none)}"
        "#overLimit{grid-template-columns:var(--missing,repeat(9,1fr));grid-template-rows:var(--missing,repeat(9,1fr))}"
        "#malformed{grid-template-columns:10px 20px;grid-template-columns:var(nope);grid-template-rows:30px 40px;grid-template-rows:var(nope)}"
        "#repeated{grid-template-columns:repeat(2,minmax(10px,1fr));grid-template-rows:20px}"
        "#fallback{grid-template-columns:var(--missing,repeat(2,minmax(10px,1fr)));grid-template-rows:var(--missing,20px)}"
        "#nested{--track:minmax(10px,1fr);grid-template-columns:repeat(2,var(--track));grid-template-rows:var(--missing,20px)}"
        "#parent{grid-template-columns:10px 20px;grid-template-rows:30px 40px}#inherit{grid-template-columns:var(--missing,inherit);grid-template-rows:var(--missing,inherit)}"
        "</style><div id=reference></div><div id=fixed></div><div id=varAfter></div><div id=normalAfter></div>"
        "<div id=impVar></div><div id=impFixed></div><div id=shorthandAfter></div><div id=shorthandBefore></div>"
        "<div id=shorthandImportant></div><div id=invalid></div><div id=badValue></div><div id=empty></div>"
        "<div id=initial></div><div id=none></div><div id=overLimit></div>"
        "<div id=malformed></div><div id=repeated></div><div id=fallback></div><div id=nested></div>"
        "<div id=parent><div id=inherit></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 120));
    same(v, "varAfter", "reference");
    same(v, "normalAfter", "fixed");
    same(v, "impVar", "reference");
    same(v, "impFixed", "fixed");
    same(v, "shorthandAfter", "fixed");
    same(v, "shorthandBefore", "reference");
    same(v, "shorthandImportant", "fixed");
    same(v, "invalid", "empty");
    same(v, "badValue", "empty");
    same(v, "initial", "empty");
    same(v, "none", "empty");
    same(v, "overLimit", "empty");
    same(v, "malformed", "fixed");
    same(v, "fallback", "repeated");
    same(v, "nested", "repeated");
    same(v, "inherit", "fixed");
    sb_view_destroy(v);
    const char page[] =
        "<style>body{margin:0;--cols:1fr 2fr;--rows:10px 20px}.grid{display:grid;width:120px;height:30px;"
        "grid-template-columns:var(--cols);grid-template-rows:var(--rows)}.wide{--cols:2fr 1fr;--rows:20px 10px}"
        ".item{background:green}</style><div id=grid class=grid><div class=item id=a></div><div class=item id=b></div><div class=item id=c></div></div>";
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
    size_t memory = v->used;
    sb_style_budget budget = {.remaining = 0, .until_poll = SB_STYLE_POLL};
    v->style_budget = &budget;
    assert(sb_document_update(v, grid, "grid wide", NULL) == -1 &&
           !strcmp(sb_view_error(v), "CSS work limit exceeded"));
    assert(v->used == memory && !strcmp(v->doc.nodes[grid].classes, "grid"));
    v->style_budget = NULL;
    assert(!sb_document_update(v, grid, "grid wide", NULL));
    geometry(v, 1, 1);
    sb_view_destroy(v);
    puts("custom property grid tracks passed");
}
