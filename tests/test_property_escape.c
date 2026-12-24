#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context; return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static const sb_style *by_id(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return &view->doc.nodes[i].style;
    assert(!"missing id"); return NULL;
}
int main(void) {
    const char html[] =
        "<style>.x{--length:37px;w\\69 dth:var(--length);\\68 eight:21px;ma\\72 gin:3px}"
        ".recovery{width:19px;bad\\;width:77px;height:9px}"
        ".invalid{width:23px;wid\\\nth:88px;height:11px}"
        ".case{\\000057IDTH:44px;\\63 olor:red!important;color:blue}</style>"
        "<div id=a class=x></div><div id=b class=x style='\\77 idth:41px;c\\6flor:red'></div>"
        "<div id=c class=recovery></div><div id=d class=invalid></div><div id=e class=case></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    const sb_style *a = by_id(view, "a"), *b = by_id(view, "b");
    const sb_style *c = by_id(view, "c"), *d = by_id(view, "d"), *e = by_id(view, "e");
    assert(a->width == 37 && a->height == 21 && a->margin[0] == 3);
    assert(b->width == 41 && b->height == 21 && b->margin[0] == 3 && b->color == 0xff0000);
    assert(c->width == 19 && c->height == 9);
    assert(d->width == 23 && d->height == 11);
    assert(e->width == 44 && e->color == 0xff0000);
    sb_view_destroy(view); puts("property escapes passed"); return 0;
}
