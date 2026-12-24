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
    if (x->grid_auto_row_count != y->grid_auto_row_count ||
        x->grid_auto_column_count != y->grid_auto_column_count)
        fprintf(stderr, "%s auto tracks %d/%d expected %d/%d\n", a, x->grid_auto_row_count,
                x->grid_auto_column_count, y->grid_auto_row_count, y->grid_auto_column_count);
    assert(x->grid_auto_row_count == y->grid_auto_row_count &&
           x->grid_auto_column_count == y->grid_auto_column_count);
    assert(!memcmp(x->grid_auto_rows, y->grid_auto_rows, sizeof x->grid_auto_rows));
    assert(!memcmp(x->grid_auto_columns, y->grid_auto_columns, sizeof x->grid_auto_columns));
}
static const sb_command *fill(sb_view *v, const char *id) {
    size_t n = idx(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL)
            return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void geometry(sb_view *v, int column, int wide, int zoom) {
    assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, 100 * zoom));
    const char *ids[] = {"a", "b", "c", "d", "e"};
    int position = 0;
    for (int i = 0; i < 5; ++i) {
        const sb_command *c = fill(v, ids[i]);
        int size = i == 0 ? 10
                          : (i % 2 ? (wide ? (column ? 8 : 7) : (column ? 4 : 3))
                                   : (wide ? (column ? 12 : 9) : (column ? 6 : 5)));
        if (column)
            assert(c->x == position * zoom && c->y == 0 && c->w == size * zoom && c->h == 10 * zoom);
        else
            assert(c->x == 0 && c->y == position * zoom && c->w == 10 * zoom && c->h == size * zoom);
        position += size;
    }
}
int main(void) {
    const char html[] =
        "<style>body{--r:3px 5px;--c:4px 6px}#reference{grid-auto-rows:3px 5px;grid-auto-columns:4px 6px}"
        "#fixed{grid-auto-rows:10px;grid-auto-columns:20px}"
        "#varAfter{grid-auto-rows:10px;grid-auto-rows:var(--r);grid-auto-columns:20px;grid-auto-columns:var(--c)}"
        "#normalAfter{grid-auto-rows:var(--r);grid-auto-rows:10px;grid-auto-columns:var(--c);grid-auto-columns:20px}"
        "#important{grid-auto-rows:var(--r)!important;grid-auto-rows:10px;grid-auto-columns:var(--c)!important;grid-auto-columns:20px}"
        "#importantFixed{grid-auto-rows:10px!important;grid-auto-rows:var(--r);grid-auto-columns:20px!important;grid-auto-columns:var(--c)}"
        "#gridAfter{grid-auto-rows:var(--r);grid-auto-columns:var(--c);grid:10px/10px}"
        "#gridBefore{grid:10px/10px;grid-auto-rows:var(--r);grid-auto-columns:var(--c)}"
        "#invalid{grid-auto-rows:10px;grid-auto-rows:var(--missing);grid-auto-columns:20px;grid-auto-columns:var(--missing)}"
        "#none{grid-auto-rows:var(--missing,initial);grid-auto-columns:var(--missing,unset)}"
        "#badValue{--bad:red;grid-auto-rows:var(--bad);grid-auto-columns:var(--bad)}"
        "#overLimit{grid-auto-rows:var(--missing,1px 2px 3px 4px 5px 6px 7px 8px 9px);"
        "grid-auto-columns:var(--missing,1px 2px 3px 4px 5px 6px 7px 8px 9px)}"
        "#percent{grid-auto-rows:var(--missing,10% 5px);grid-auto-columns:var(--missing,2px 25%)}"
        "#percentReference{grid-auto-rows:10% 5px;grid-auto-columns:2px 25%}"
        "#malformed{grid-auto-rows:10px;grid-auto-rows:var(nope);grid-auto-columns:20px;grid-auto-columns:var(nope)}"
        "#fallback{grid-auto-rows:var(--missing,3px 5px);grid-auto-columns:var(--missing,4px 6px)}"
        "#parent{grid-auto-rows:3px 5px;grid-auto-columns:4px 6px}#inherit{grid-auto-rows:var(--missing,inherit);grid-auto-columns:var(--missing,inherit)}"
        "</style><div id=reference></div><div id=fixed></div><div id=varAfter></div><div id=normalAfter></div>"
        "<div id=important></div><div id=importantFixed></div><div id=gridAfter></div><div id=gridBefore></div>"
        "<div id=invalid></div><div id=none></div><div id=badValue></div><div id=overLimit></div><div id=empty></div>"
        "<div id=percent></div><div id=percentReference></div><div id=malformed></div>"
        "<div id=fallback></div><div id=parent><div id=inherit></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    same(v, "varAfter", "reference");
    same(v, "normalAfter", "fixed");
    same(v, "important", "reference");
    same(v, "importantFixed", "fixed");
    same(v, "gridAfter", "empty");
    same(v, "gridBefore", "reference");
    same(v, "invalid", "empty");
    same(v, "none", "empty");
    same(v, "badValue", "empty");
    same(v, "overLimit", "empty");
    same(v, "percent", "percentReference");
    same(v, "malformed", "fixed");
    same(v, "fallback", "reference");
    same(v, "inherit", "reference");
    sb_view_destroy(v);
    for (int column = 0; column <= 1; ++column) {
        char page[1024];
        int n = snprintf(
            page, sizeof page,
            "<style>body{margin:0;--r:3px 5px;--c:4px 6px}.grid{display:grid;grid-template-columns:10px;grid-template-rows:10px;grid-auto-rows:var(--r);grid-auto-columns:var(--c);align-content:start;justify-content:start;%s}.wide{--r:7px 9px;--c:8px 12px}.item{background:green}</style><div id=grid class=grid><div id=a class=item></div><div id=b class=item></div><div id=c class=item></div><div id=d class=item></div><div id=e class=item></div></div>",
            column ? "grid-auto-flow:column" : "grid-auto-flow:row");
        assert(n > 0 && (size_t)n < sizeof page);
        v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 100));
        size_t grid = idx(v, "grid");
        for (int z = 1; z <= 2; ++z)
            geometry(v, column, 0, z);
        assert(!sb_document_update(v, grid, "grid wide", NULL));
        for (int z = 1; z <= 2; ++z)
            geometry(v, column, 1, z);
        assert(!sb_document_update(v, grid, "grid", NULL));
        for (int z = 1; z <= 2; ++z)
            geometry(v, column, 0, z);
        sb_view_destroy(v);
    }
    puts("custom property implicit grid tracks passed");
}
