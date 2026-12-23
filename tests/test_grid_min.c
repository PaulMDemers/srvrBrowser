#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context; return (sb_metrics){(int)strlen(text) * size * 5 / 16, size, 0};
}
static sb_view *page(const char *html) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    return v;
}
static const sb_command *fill(const sb_view *v, const char *id) {
    for (size_t n = 0; n < v->doc.count; ++n)
        if (!strcmp(v->doc.nodes[n].id, id))
            for (size_t i = 0; i < v->layout.count; ++i)
                if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL)
                    return &v->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void fixed_clamps_and_center(void) {
    static const struct { const char *clamp; int width, x; } cases[] = {
        {"",32,34}, {"max-width:24px;",24,38}, {"min-width:50px;",50,25}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[768];
        int n = snprintf(html, sizeof html,
            "<div style='width:100px'><div id=g style='display:grid;width:min-content;%s"
            "margin-left:auto;margin-right:auto;height:10px;grid-template-columns:"
            "minmax(10px,20px) minmax(20px,30px);column-gap:2px;background:red'></div></div>",
            cases[i].clamp);
        assert(n > 0 && (size_t)n < sizeof html); sb_view *v = page(html);
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            assert(fill(v,"g")->w == cases[i].width*z && fill(v,"g")->x == cases[i].x*z);
        }
        sb_view_destroy(v);
    }
}
static void implicit_columns(void) {
    for (int fixed = 0; fixed < 2; ++fixed) {
        char html[768];
        int n = snprintf(html, sizeof html,
            "<div id=g style='display:grid;width:min-content;grid-template-columns:"
            "minmax(10px,20px) minmax(20px,30px);grid-template-rows:10px;"
            "column-gap:2px;%sbackground:red'>"
            "<div id=a style='grid-column:3 / 4;grid-row:1 / 2;width:12px;background:blue'></div></div>",
            fixed ? "grid-auto-columns:12px;" : "grid-auto-columns:auto;");
        assert(n > 0 && (size_t)n < sizeof html); sb_view *v = page(html);
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v,z*100));
            assert(fill(v,"g")->w == 46*z && fill(v,"a")->x == 34*z && fill(v,"a")->w == 12*z);
        }
        sb_view_destroy(v);
    }
}
static void text_and_flex(void) {
    const char *html[] = {
        "<div id=g style='width:min-content;background:red'>aaaa bbbb</div>",
        "<div id=g style='display:grid;width:min-content;background:red'><div>aaaa bbbb</div></div>",
        "<div style='display:flex;width:100px'><div id=g style='display:grid;width:min-content;"
        "height:10px;grid-template-columns:minmax(10px,20px) minmax(20px,30px);"
        "column-gap:2px;background:red'></div><div id=s style='flex:none;width:10px;height:10px;"
        "background:blue'></div></div>"
    };
    const int widths[] = {20,20,32};
    for (int i = 0; i < 3; ++i) {
        sb_view *v = page(html[i]);
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v,z*100));
            assert(fill(v,"g")->w == widths[i]*z);
            if (i == 2) assert(fill(v,"s")->x == 32*z && fill(v,"s")->w == 10*z);
        }
        sb_view_destroy(v);
    }
}
static void minor_axis_placement(void) {
    for (int column = 0; column < 2; ++column) for (int dense = 0; dense < 2; ++dense) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<div id=g style='display:grid;width:min-content;grid-auto-flow:%s%s;"
            "grid-template-columns:%s;grid-template-rows:%s;background:red'>"
            "<div id=a style='grid-%s:3;background:blue'></div>"
            "<div id=b style='background:green'></div>"
            "<div id=c style='grid-%s:2;background:yellow'></div></div>",
            column ? "column" : "row", dense ? " dense" : "",
            column ? "10px 10px" : "10px 10px 10px",
            column ? "10px 10px 10px" : "10px 10px",
            column ? "row" : "column", column ? "row" : "column");
        assert(n > 0 && (size_t)n < sizeof html); sb_view *v = page(html);
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v,z*100));
            const sb_command *a = fill(v,"a"), *b = fill(v,"b"), *c = fill(v,"c");
            assert(a->x == (column ? 0 : 20)*z && a->y == (column ? 20 : 0)*z);
            assert(b->x == (column && !dense ? 10 : 0)*z && b->y == (!column && !dense ? 10 : 0)*z);
            assert(c->x == (column ? (dense ? 0 : 10) : 10)*z &&
                   c->y == (column ? 10 : (dense ? 0 : 10))*z);
        }
        sb_view_destroy(v);
    }
    const char html[] = "<div id=g style='display:grid;width:min-content;"
        "grid-template-columns:10px 20px;grid-auto-columns:12px;grid-template-rows:10px;"
        "column-gap:2px;background:red'><div id=a style='grid-column:3;background:blue'></div></div>";
    sb_view *v = page(html);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v,z*100));
        assert(fill(v,"g")->w == 46*z && fill(v,"a")->x == 34*z && fill(v,"a")->y == 0 && fill(v,"a")->w == 12*z);
    }
    sb_view_destroy(v);
}
int main(void) {
    fixed_clamps_and_center(); implicit_columns(); text_and_flex(); minor_axis_placement();
    puts("grid min-content geometry passed"); return 0;
}
