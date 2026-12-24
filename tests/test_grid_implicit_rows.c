#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}

static void expect(const sb_view *v, const char *id, int x, int y, int width, int height) {
    int z = sb_view_zoom(v) / 100;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *box = &v->layout.commands[i];
        if (box->op != SB_PUSH_CLIP || strcmp(v->doc.nodes[box->node].id, id)) continue;
        assert(box->x == x * z && box->y == y * z && box->w == width * z && box->h == height * z);
        return;
    }
    assert(!"missing grid box");
}

int main(void) {
    const char page[] =
        "<style>body{margin:0}.grid{display:grid;grid-template-columns:80px 100px;row-gap:4px}"
        "a{display:block;background:blue;grid-column:1;grid-row:2;height:18px}"
        "#b{grid-column:2;grid-row:1;height:23px}#c{grid-column:1;grid-row:1;height:9px}"
        "#tail{display:grid;grid-template-rows:10px;grid-template-columns:50px;row-gap:3px}"
        "#d{grid-column:1;grid-row:3;height:15px}</style>"
        "<div id=g class=grid><a id=a href=target></a><div id=b></div><div id=c></div></div>"
        "<div id=tail><div id=d></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100) && !sb_view_layout(view, 480 * z));
        expect(view, "g", 0, 0, 480, 45);
        expect(view, "a", 0, 27, 80, 18);
        expect(view, "b", 80, 0, 100, 23);
        expect(view, "c", 0, 0, 80, 9);
        /* Empty row 2 has zero height but both adjacent gaps survive. */
        expect(view, "tail", 0, 45, 480, 31);
        expect(view, "d", 0, 61, 50, 15);
        assert(!sb_view_link_at(view, 1, 26 * z));
        size_t link = sb_view_link_at(view, 1, 27 * z);
        assert(link && !strcmp(sb_view_link_href(view, link), "target"));
        assert(!sb_view_link_at(view, 1, 45 * z));
    }
    sb_view_destroy(view);
    puts("implicit auto row placement passed");
    return 0;
}
