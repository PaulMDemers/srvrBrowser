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
static void inset(sb_view *v, const char *id, unsigned mask, const int expected[4]) {
    sb_style *s = &v->doc.nodes[index_of(v, id)].style;
    if (s->inset_mask != mask)
        fprintf(stderr, "%s mask %u expected %u\n", id, s->inset_mask, mask);
    assert(s->inset_mask == mask);
    for (int i = 0; i < 4; ++i)
        if (mask & (1u << i)) {
            if (s->inset[i] != expected[i])
                fprintf(stderr, "%s side %d got %d expected %d\n", id, i, s->inset[i], expected[i]);
            assert(s->inset[i] == expected[i]);
        }
}
static const sb_command *fill(sb_view *v, const char *id) {
    size_t node = index_of(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_FILL)
            return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void geometry(sb_view *v, int zoom, int wide) {
    assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, 100 * zoom));
    const sb_command *c = fill(v, "box");
    assert(c->x == (wide ? 40 : 20) * zoom && c->y == (wide ? 20 : 10) * zoom && c->w == 10 * zoom &&
           c->h == 10 * zoom);
}
int main(void) {
    const int a[4] = {1, 1, 1, 5}, b[4] = {1, 1, 1, 1}, all[4] = {10, 20, 30, 40}, empty[4] = {0};
    const int negative[4] = {-4, 0, 0, 16};
    const char html[] =
        "<style>body{margin:0}#before{inset:1px;left:var(--x,5px)}"
        "#after{left:var(--x,5px);inset:1px}#invalid{left:9px;left:var(--missing)}"
        "#short{--i:10px 20px 30px 40px;inset:var(--i)}#shortInvalid{inset:9px;inset:var(--missing)}"
        "#priority{inset:var(--missing,10px 20px 30px 40px)!important;left:7px}"
        "#long{top:var(--t,10px);right:var(--r,20px);bottom:var(--b,30px);left:var(--l,40px)}"
        "#malformed{inset:9px;inset:var(nope)}#mixed{inset:9px;inset:var(--x,initial 3px)}"
        "#negative{top:var(--t,-4px);left:var(--l,1em)}#auto{left:var(--l,auto)}"
        "#percent{top:var(--a,25%);left:var(--b,-10%)}"
        "#parent{inset:10px 20px 30px 40px}#inherit{inset:var(--missing,inherit)}"
        "</style><div id=before></div><div id=after></div><div id=invalid></div><div id=short></div>"
        "<div id=shortInvalid></div><div id=priority></div><div id=percent></div><div id=long></div>"
        "<div id=malformed></div><div id=mixed></div><div id=negative></div><div id=auto></div>"
        "<div id=parent><div id=inherit></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    inset(v, "before", 15, a);
    inset(v, "after", 15, b);
    inset(v, "invalid", 0, empty);
    inset(v, "short", 15, all);
    inset(v, "shortInvalid", 0, empty);
    inset(v, "priority", 15, all);
    inset(v, "inherit", 15, all);
    const int nines[4] = {9, 9, 9, 9};
    inset(v, "long", 15, all);
    inset(v, "malformed", 15, nines);
    inset(v, "mixed", 0, empty);
    inset(v, "negative", 9, negative);
    inset(v, "auto", 0, empty);
    sb_style *p = &v->doc.nodes[index_of(v, "percent")].style;
    assert(p->inset_mask == 9 && p->inset_percent == 9 && p->inset[0] == 2500 && p->inset[3] == -1000);
    sb_view_destroy(v);
    const char page[] =
        "<style>body{margin:0}.parent{position:relative;width:100px;height:80px}"
        ".box{position:absolute;width:10px;height:10px;--x:20px;--y:10px;inset:var(--y) auto auto var(--x);background:green}"
        ".wide{--x:40px;--y:20px}</style><div class=parent><div id=box class=box></div></div>";
    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 100));
    size_t box = index_of(v, "box");
    for (int z = 1; z <= 2; ++z)
        geometry(v, z, 0);
    assert(!sb_document_update(v, box, "box wide", NULL));
    for (int z = 1; z <= 2; ++z)
        geometry(v, z, 1);
    assert(!sb_document_update(v, box, "box", NULL));
    for (int z = 1; z <= 2; ++z)
        geometry(v, z, 0);
    sb_view_destroy(v);
    puts("custom property insets passed");
}
