#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *page(const char *css) {
    const char *body = "<main id=outer class=box>"
        "<div id=a class=x></div> text <div id=b class=skip></div>"
        "<div id=c class=x style='display:none'><span class=hit></span></div>"
        "<span id=d class=x></span><div id=e class=x><span class=hit></span></div></main>";
    char html[8192];
    int n = snprintf(html, sizeof html, "<html><head><style>%s</style></head><body>%s</body></html>",
                     css, body);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    return v;
}
static const sb_style *style(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return &v->doc.nodes[i].style;
    assert(!"missing element");
    return NULL;
}
static void filtered(void) {
    sb_view *v = page(
        "#outer > :nth-child(2 of .x){width:11px}"
        "#outer > :nth-last-child(2 of .x){height:12px}"
        "#outer > :nth-child(odd of .x){padding:3px}"
        "#outer > :nth-child(2 of :is(div,span):not(.skip):has(> .hit)){margin-left:4px}"
        "#outer > :nth-last-child(2 of :has(> .hit)){margin-right:5px}"
        "#outer > :nth-child(3 of .box > .x){min-width:6px}"
        "#outer > :nth-child(2 of :is(:unsupported,.x)){max-width:7px}"
        ":root:nth-child(1 of :root){height:15px}"
        ":root:nth-last-child(1 of :root){width:16px}"
        ":nth-child(1 of .x,#never){color:red}.x{color:blue}");
    const sb_style *a = style(v, "a"), *b = style(v, "b"), *c = style(v, "c");
    const sb_style *d = style(v, "d"), *e = style(v, "e");
    assert(!a->width && !b->width && c->width == 11 && !d->width && !e->width);
    assert(!a->height && !c->height && d->height == 12 && !e->height);
    assert(a->padding[0] == 3 && !c->padding[0] && d->padding[0] == 3 && !e->padding[0]);
    assert(!c->margin[3] && e->margin[3] == 4 && c->margin[1] == 5);
    assert(d->min_width == 6 && c->max_width == 7 && !a->max_width);
    assert(a->color == 0xff0000 && c->color == 0x0000ff);
    assert(v->doc.nodes[0].style.height == 15 && v->doc.nodes[0].style.width == 16);
    sb_view_destroy(v);
}
static void invalid(void) {
    sb_view *v = page(
        "#e{width:8px}"
        ":nth-child(1 of .x,:unsupported),#e{border:2px solid red}"
        "#e:nth-child(1 of){width:20px}"
        "#e:nth-child(1 of > .x){height:21px}"
        "#e:nth-of-type(1 of .x){padding:5px}"
        "#e:nth-last-of-type(1 of .x){margin-left:6px}"
        "#e:nth-child(1 of .x,){min-width:7px}"
        "#e:nth-last-child(1 of .x,:unsupported){max-width:9px}");
    const sb_style *e = style(v, "e");
    assert(e->width == 8 && !e->height && !e->border && !e->padding[0]);
    assert(!e->margin[3] && !e->min_width && !e->max_width);
    sb_view_destroy(v);
}
int main(void) {
    filtered();
    invalid();
    puts("CSS filtered nth-child selectors passed");
    return 0;
}
