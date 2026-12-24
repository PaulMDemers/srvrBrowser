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
/* Boundaries, invalid fallbacks and percent-dependent values must stay
 * distinguishable from the fixed fractional tag through the cascade. */
static void edge_cases(void) {
    const char html[] =
        "<style>#a{gap:0}#b{gap:.0001px}#c{gap:32766.5px}"
        "#d{gap:2px;gap:32767.1px}#e{gap:2px;gap:-.5px}"
        "#f{gap:calc(0px - .5px)}#g{gap:1px;gap:calc(1px / 0)}"
        "#h{gap:0%}#j{--bad:-1px;gap:var(--bad)}"
        "#k{gap:calc(5% + 3px)}#m{--a:1.25px;--b:var(--a);gap:var(--b)}"
        "</style><div id=a></div><div id=b></div><div id=c></div>"
        "<div id=d></div><div id=e></div><div id=f></div><div id=g></div>"
        "<div id=h></div><div id=j></div><div id=k></div><div id=m></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    const char *ids[] = {"a", "b", "c", "d", "e", "f", "g", "h", "j", "k", "m"};
    const sb_style *s[sizeof ids / sizeof ids[0]];
    for (size_t i = 0; i < sizeof ids / sizeof ids[0]; ++i) s[i] = &v->doc.nodes[node(v, ids[i])].style;
    assert(s[0]->gap == 0 && !s[0]->gap_percent);
    assert(s[1]->gap == 0 && !s[1]->gap_percent);
    assert(s[2]->gap == SB_GAP_FRACTION + 32766 * SB_GAP_SCALE + SB_GAP_SCALE / 2);
    assert(!s[2]->gap_percent && sb_gap_fraction(s[2]->gap));
    assert(s[3]->gap == 2 && s[4]->gap == 2);
    assert(s[5]->gap == 0 && s[6]->gap == 1);
    assert(s[7]->gap == 0 && s[7]->gap_percent);
    assert(s[8]->gap == 0 && !s[8]->gap_percent);
    assert(s[9]->gap < -SB_CALC_BASE && s[9]->gap_percent);
    assert(s[10]->gap == SB_GAP_FRACTION + 5 * SB_GAP_SCALE / 4 && !s[10]->gap_percent);
    sb_view_destroy(v);
}
static void percentage_geometry(void) {
    const char html[] =
        "<style>body{margin:0}.grid{display:grid;width:100px;"
        "grid-template-columns:repeat(3,10px);gap:10%}.flex{display:flex;width:100px;gap:10%}"
        ".mixed{gap:calc(10% + 3px)}.grid div,.flex div{width:10px;height:10px;background:red}"
        "</style><div class=grid><div id=a></div><div id=b></div><div id=c></div></div>"
        "<div class=flex><div id=d></div><div id=e></div><div id=f></div></div>"
        "<div class='grid mixed'><div id=g></div><div id=h></div><div id=i></div></div>"
        "<div class='flex mixed'><div id=j></div><div id=k></div><div id=l></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, 100 * zoom));
        assert(fill(v, "b")->x - fill(v, "a")->x == 20 * zoom);
        assert(fill(v, "c")->x - fill(v, "a")->x == 40 * zoom);
        assert(fill(v, "e")->x - fill(v, "d")->x == 20 * zoom);
        assert(fill(v, "f")->x - fill(v, "d")->x == 40 * zoom);
        assert(fill(v, "h")->x - fill(v, "g")->x == 23 * zoom);
        assert(fill(v, "i")->x - fill(v, "g")->x == 46 * zoom);
        assert(fill(v, "k")->x - fill(v, "j")->x == 23 * zoom);
        assert(fill(v, "l")->x - fill(v, "j")->x == 46 * zoom);
    }
    sb_view_destroy(v);
}
static void signed_zero(void) {
    const char html[] =
        "<style>#a{gap:5px;gap:-0px}#b{gap:5px;gap:-.000%}"
        "#c{gap:5px;gap:-0}#d{gap:5px;gap:-0.00rem}"
        "#e{gap:5px;gap:-.0000001px}#f{gap:5px;gap:-.001%}"
        "#g{gap:5px;gap:-.0001em}#h{gap:5px;gap:-0.%}"
        "#j{gap:5px;gap:--0px}#k{--zero:-0px;gap:var(--zero)}"
        "#l{gap:inherit}#m{gap:5px;gap:+0.00%}#n{gap:5px;gap:+0.0px}"
        "#o{gap:+1.5px}#p{gap:5px;gap:.000%}#q{gap:5px;gap:0.0}"
        "#r{gap:5px;gap:0.000px}#s{gap:5px;gap:-0..0px}</style>"
        "<div id=a></div><div id=b><div id=l></div></div>"
        "<div id=c></div><div id=d></div><div id=e></div><div id=f></div>"
        "<div id=g></div><div id=h></div><div id=j></div><div id=k></div>"
        "<div id=m></div><div id=n></div><div id=o></div>"
        "<div id=p></div><div id=q></div><div id=r></div><div id=s></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    const char *zeros[] = {"a", "c", "d", "k", "n", "q", "r"};
    for (size_t i = 0; i < sizeof zeros / sizeof zeros[0]; ++i) {
        const sb_style *style = &v->doc.nodes[node(v, zeros[i])].style;
        assert(style->gap == 0 && !style->gap_percent && style->row_gap == 0 && !style->row_gap_percent);
    }
    const sb_style *percent = &v->doc.nodes[node(v, "b")].style;
    const sb_style *inherited = &v->doc.nodes[node(v, "l")].style;
    assert(percent->gap == 0 && percent->gap_percent && percent->row_gap_percent);
    assert(inherited->gap == 0 && inherited->gap_percent && inherited->row_gap_percent);
    const sb_style *positive = &v->doc.nodes[node(v, "m")].style;
    assert(positive->gap == 0 && positive->gap_percent && positive->row_gap_percent);
    const sb_style *unsigned_percent = &v->doc.nodes[node(v, "p")].style;
    assert(unsigned_percent->gap == 0 && unsigned_percent->gap_percent && unsigned_percent->row_gap_percent);
    const sb_style *nonzero = &v->doc.nodes[node(v, "o")].style;
    assert(nonzero->gap == SB_GAP_FRACTION + 3 * SB_GAP_SCALE / 2);
    const char *invalid[] = {"e", "f", "g", "h", "j", "s"};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        const sb_style *style = &v->doc.nodes[node(v, invalid[i])].style;
        assert(style->gap == 5 && !style->gap_percent && style->row_gap == 5 && !style->row_gap_percent);
    }
    sb_view_destroy(v);
}
int main(void) {
    cascade();
    edge_cases();
    signed_zero();
    geometry();
    percentage_geometry();
    puts("fractional fixed gaps passed");
    return 0;
}
