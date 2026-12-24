#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context; return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static const sb_command *fill(const sb_view *view, const char *id) {
    for (size_t n = 0; n < view->doc.count; ++n)
        if (!strcmp(view->doc.nodes[n].id, id))
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL)
                    return &view->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void check(int reverse, int dense) {
    const char *a = "<div id=a></div>";
    const char *b = "<div id=b style='grid-column:1;grid-row:1'></div>";
    const char *c = "<div id=c></div>";
    const char *d = "<div id=d style='grid-column:2;grid-row:2'></div>";
    char html[1536];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:20px 30px;"
        "column-gap:5px;row-gap:3px;width:max-content;grid-auto-flow:%s;background:red}"
        "#g>div{height:10px;background:blue}</style><div id=g>%s%s%s%s</div>",
        dense ? "row dense" : "row", reverse ? d : a, reverse ? c : b,
        reverse ? b : c, reverse ? a : d);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        const sb_command *ca = fill(view,"a"), *cb = fill(view,"b"), *cc = fill(view,"c"), *cd = fill(view,"d");
        if (ca->x != (reverse ? 0 : 25) * z || cb->x != 0 || cb->y != 0 ||
            cc->x != (reverse ? 25 : 0) * z || cd->x != 25 * z || cd->y != 13 * z)
            fprintf(stderr,"reverse %d dense %d z %d: a %d,%d b %d,%d c %d,%d d %d,%d\n",
                    reverse,dense,z,ca->x,ca->y,cb->x,cb->y,cc->x,cc->y,cd->x,cd->y);
        assert(ca->x == (reverse ? 0 : 25) * z && ca->y == (reverse ? 13 : 0) * z);
        assert(cb->x == 0 && cb->y == 0);
        assert(cc->x == (reverse ? 25 : 0) * z && cc->y == (reverse ? 0 : 13) * z);
        assert(cd->x == 25 * z && cd->y == 13 * z);
        assert(fill(view,"g")->w == 55 * z && fill(view,"g")->h == 23 * z);
    }
    sb_view_destroy(view);
}
/* A later explicit item expands the implicit column range before any
 * automatic item is placed. Two definite items can share one cell. */
static void implicit_column(int patterned_rows) {
    char html[1536];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:20px 30px;"
        "grid-auto-columns:15px;%scolumn-gap:5px;row-gap:3px;background:red}"
        "#g>div{height:10px;background:blue}</style><div id=g>"
        "<div id=a></div><div id=b style='grid-row:1;grid-column:2'></div>"
        "<div id=c style='grid-row:1;grid-column:2'></div><div id=d></div>"
        "<div id=e style='grid-row:2;grid-column:3'></div><div id=f></div></div>",
        patterned_rows ? "grid-auto-rows:10px;" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        assert(fill(view,"g")->w == 75 * z && fill(view,"g")->h == 23 * z);
        assert(fill(view,"a")->x == 0 && fill(view,"a")->y == 0);
        assert(fill(view,"b")->x == 25 * z && fill(view,"b")->y == 0);
        assert(fill(view,"c")->x == 25 * z && fill(view,"c")->y == 0);
        assert(fill(view,"d")->x == 60 * z && fill(view,"d")->y == 0);
        assert(fill(view,"e")->x == 60 * z && fill(view,"e")->y == 13 * z);
        assert(fill(view,"f")->x == 0 && fill(view,"f")->y == 13 * z);
    }
    sb_view_destroy(view);
}

int main(void) {
    for (int reverse = 0; reverse < 2; ++reverse)
        for (int dense = 0; dense < 2; ++dense) check(reverse, dense);
    implicit_column(0);
    implicit_column(1);
    puts("mixed explicit and automatic grid placement passed"); return 0;
}
