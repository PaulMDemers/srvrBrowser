#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static size_t index_of(sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    assert(!"missing node");
    return 0;
}
static const sb_command *fill(sb_view *v, const char *id) {
    size_t n = index_of(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL)
            return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void gaps(sb_view *v, const char *id, int row, int col) {
    sb_style *s = &v->doc.nodes[index_of(v, id)].style;
    if (s->row_gap != row || s->gap != col)
        fprintf(stderr, "%s: got %d/%d expected %d/%d\n", id, s->row_gap, s->gap, row, col);
    assert(s->row_gap == row && s->gap == col);
}
static void geometry(sb_view *v, int grid, int wide, int zoom) {
    assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, 100 * zoom));
    const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c");
    int bx = wide ? (grid ? 22 : 0) : 16, by = wide ? (grid ? 0 : 18) : 0, cy = wide ? (grid ? 18 : 36) : 14;
    assert(a->x == 0 && b->x - a->x == bx * zoom && b->y - a->y == by * zoom && c->x == 0 &&
           c->y - a->y == cy * zoom);
}
int main(void) {
    const char html[] =
        "<style>body{margin:0}#before{gap:1px;row-gap:var(--r,5px)}"
        "#after{row-gap:var(--r,5px);gap:1px}#invalid{gap:9px;gap:var(--missing)}"
        "#invalidValue{--x:red;row-gap:9px;row-gap:var(--x);column-gap:9px;column-gap:var(--x)}"
        "#priority{gap:var(--missing,4px 6px)!important;row-gap:9px}"
        "#fallback{row-gap:var(--r,4px);column-gap:var(--c,6px)}"
        "#single{gap:var(--missing,3px)}#percent{gap:var(--missing,10% 5%)}"
        "#malformed{gap:9px;gap:var(nope)}#mixed{gap:9px;gap:var(--missing,inherit 3px)}"
        "#override{gap:var(--missing,4px 6px);column-gap:12px!important}"
        "#parent{gap:3px 7px}#inherit{row-gap:var(--r,inherit);column-gap:var(--c,inherit)}"
        "</style><div id=before></div><div id=after></div><div id=invalid></div>"
        "<div id=invalidValue></div><div id=priority></div><div id=fallback></div>"
        "<div id=single></div><div id=percent></div><div id=malformed></div><div id=mixed></div><div id=override></div>"
        "<div id=parent><div id=inherit></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    gaps(v, "before", 5, 1);
    gaps(v, "after", 1, 1);
    gaps(v, "invalid", 0, 0);
    gaps(v, "invalidValue", 0, 0);
    gaps(v, "priority", 4, 6);
    gaps(v, "fallback", 4, 6);
    gaps(v, "inherit", 3, 7);
    gaps(v, "single", 3, 3);
    gaps(v, "malformed", 9, 9);
    gaps(v, "mixed", 0, 0);
    gaps(v, "override", 4, 12);
    sb_style *percent = &v->doc.nodes[index_of(v, "percent")].style;
    assert(percent->row_gap_percent && percent->gap_percent && percent->row_gap == 10 && percent->gap == 5);
    sb_view_destroy(v);
    for (int grid = 0; grid <= 1; ++grid) {
        char page[1024];
        int n = snprintf(
            page, sizeof page,
            "<style>body{margin:0}.box{--g:4px 6px;gap:var(--g);width:30px;%s}"
            ".item{width:10px;height:10px;background:green}.wide{--g:8px 12px}</style>"
            "<div id=box class=box><div id=a class=item></div><div id=b class=item></div><div id=c class=item></div></div>",
            grid ? "display:grid;grid-template-columns:10px 10px;grid-template-rows:10px 10px"
                 : "display:flex;flex-wrap:wrap");
        assert(n > 0 && (size_t)n < sizeof page);
        v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 100));
        size_t box = index_of(v, "box");
        for (int z = 1; z <= 2; ++z)
            geometry(v, grid, 0, z);
        assert(!sb_document_update(v, box, "box wide", NULL));
        for (int z = 1; z <= 2; ++z)
            geometry(v, grid, 1, z);
        assert(!sb_document_update(v, box, "box", NULL));
        for (int z = 1; z <= 2; ++z)
            geometry(v, grid, 0, z);
        sb_view_destroy(v);
    }
    puts("custom property gaps passed");
}
