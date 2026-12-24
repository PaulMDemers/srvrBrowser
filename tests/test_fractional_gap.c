#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * size / 2, size, 0};
}
static size_t node(sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}
static const sb_command *fill(sb_view *v, const char *id) {
    size_t n = node(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL)
            return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void geometry(void) {
    const char html[] =
        "<style>body{margin:0}#g{display:grid;width:80px;"
        "grid-template-columns:repeat(3,10px);grid-template-rows:repeat(3,10px);gap:3.5px}"
        "#g div,#f div{background:red}#f{display:flex;gap:3.5px}#f div{width:10px;height:10px}"
        "</style><div id=g><div id=a></div><div id=b></div><div id=c></div>"
        "<div id=d></div><div id=e></div><div id=h></div><div id=i></div><div></div><div></div></div>"
        "<div id=f><div id=x></div><div id=y></div><div id=z></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    const int zoom[] = {100, 150, 200};
    const int grid[][3] = {{0, 14, 27}, {0, 20, 41}, {0, 27, 54}};
    for (size_t i = 0; i < sizeof zoom / sizeof zoom[0]; ++i) {
        assert(!sb_view_set_zoom(v, zoom[i]));
        const sb_command *a = fill(v,"a"), *b = fill(v,"b"), *c = fill(v,"c");
        const sb_command *d = fill(v,"d"), *e = fill(v,"e"), *h = fill(v,"h");
        assert(a->x == grid[i][0] && b->x == grid[i][1] && c->x == grid[i][2]);
        assert(d->y - a->y == grid[i][1] && e->y - b->y == grid[i][1] && h->y - c->y == grid[i][1]);
        assert(fill(v,"i")->y - a->y == grid[i][2]);
        if (zoom[i] == 200) {
            assert(fill(v,"y")->x - fill(v,"x")->x == 27);
            assert(fill(v,"z")->x - fill(v,"x")->x == 54);
        }
    }
    sb_view_destroy(v);
}
static void cascade(void) {
    const char html[] =
        "<style>#p{gap:3.5px 1.25px}#q{gap:inherit}#r{gap:calc(7px / 2) 2.5px}"
        "#s{gap:3.5px;gap:-2px}#t{--g:3.5px;gap:var(--g)}#u{gap:2px 5%}</style>"
        "<div id=p><div id=q></div></div><div id=r></div><div id=s></div><div id=t></div><div id=u></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    const sb_style *p = &v->doc.nodes[node(v,"p")].style, *q = &v->doc.nodes[node(v,"q")].style;
    const sb_style *r = &v->doc.nodes[node(v,"r")].style, *s = &v->doc.nodes[node(v,"s")].style;
    const sb_style *t = &v->doc.nodes[node(v,"t")].style, *u = &v->doc.nodes[node(v,"u")].style;
    assert(!p->gap_percent && !p->row_gap_percent && p->row_gap == SB_GAP_FRACTION + 14336 && p->gap == SB_GAP_FRACTION + 5120);
    assert(q->row_gap == p->row_gap && q->gap == p->gap);
    assert(r->row_gap == p->row_gap && r->gap == SB_GAP_FRACTION + 10240);
    assert(s->row_gap == p->row_gap && s->gap == p->row_gap);
    assert(t->row_gap == p->row_gap && t->gap == p->row_gap);
    assert(u->row_gap == 2 && !u->row_gap_percent && u->gap == 5 && u->gap_percent);
    sb_view_destroy(v);
}
int main(void) {
    cascade();
    geometry();
    puts("fractional fixed gaps passed");
    return 0;
}
