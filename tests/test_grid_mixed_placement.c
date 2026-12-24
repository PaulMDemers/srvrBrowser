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
/* Two automatic spans leave a hole. A change to the inherited custom
 * property must move only the final item into that hole, then undo it. */
static void variable_auto_flow(void) {
    const char html[] =
        "<style>body{margin:0}.grid{display:grid;grid-template-columns:repeat(3,10px);"
        "grid-auto-rows:10px;grid-auto-flow:var(--flow);background:red}"
        ".outer{--flow:row}.dense{--flow:row dense}.item{background:green}"
        ".span{grid-column:span 2}</style>"
        "<div id=outer class=outer style='background:blue'><div class=grid>"
        "<div id=a class='item span'></div><div id=b class='item span'></div>"
        "<div id=c class=item></div></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, sizeof html - 1) && !sb_view_layout(v, 100));
    size_t outer = fill(v, "outer")->node;
    for (int step = 0; step < 3; ++step) {
        if (step) assert(!sb_document_update(v, outer, step == 1 ? "outer dense" : "outer", NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, 100 * z));
            const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c");
            assert(a->x == 0 && a->y == 0 && a->w == 20 * z && a->h == 10 * z);
            assert(b->x == 0 && b->y == 10 * z && b->w == 20 * z && b->h == 10 * z);
            assert(c->x == 20 * z && c->y == (step == 1 ? 0 : 10 * z) && c->w == 10 * z);
        }
    }
    sb_view_destroy(v);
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

static void slot_only(int dense) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px 10px 10px;"
        "grid-auto-flow:%s;row-gap:2px;background:red}#g>div{height:10px;background:blue}</style>"
        "<div id=g><div id=a style='grid-column:3'></div><div id=b style='grid-column:1'></div>"
        "<div id=c></div><div id=d style='grid-column:3'></div><div id=e></div></div>",
        dense ? "row dense" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int x[] = {20,0,10,20,0}, sparse[] = {0,12,12,12,24}, packed[] = {0,0,0,12,12};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int i = 0; i < 5; ++i) {
            const sb_command *box = fill(view, ids[i]);
            if (box->x != x[i] * z || box->y != (dense ? packed[i] : sparse[i]) * z)
                fprintf(stderr,"slot %s dense %d zoom %d: %d,%d expected %d,%d\n",ids[i],dense,z,
                        box->x,box->y,x[i] * z,(dense ? packed[i] : sparse[i]) * z);
            assert(box->x == x[i] * z && box->y == (dense ? packed[i] : sparse[i]) * z);
        }
    }
    sb_view_destroy(view);
}
static void line_only(int dense) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px 10px 10px;"
        "grid-auto-flow:%s;row-gap:2px;background:red}#g>div{height:10px;background:blue}</style>"
        "<div id=g><div id=a></div><div id=b style='grid-row:1'></div><div id=c></div>"
        "<div id=d style='grid-row:2'></div><div id=e></div><div id=f style='grid-row:1'></div></div>",
        dense ? "row dense" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int x[] = {20,0,10,0,20,10}, y[] = {0,0,12,12,12,0};
    const char *ids[] = {"a","b","c","d","e","f"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int i = 0; i < 6; ++i) {
            const sb_command *box = fill(view, ids[i]);
            if (box->x != x[i] * z || box->y != y[i] * z)
                fprintf(stderr,"line %s dense %d zoom %d: %d,%d expected %d,%d\n",ids[i],dense,z,
                        box->x,box->y,x[i] * z,y[i] * z);
            assert(box->x == x[i] * z && box->y == y[i] * z);
        }
    }
    sb_view_destroy(view);
}

/* Definite cells are reserved before the remaining auto-row items run.
 * A column-locked item can move the sparse cursor to the next row. */
static void slot_and_definite(int dense) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px 10px 10px;"
        "grid-auto-flow:%s;row-gap:2px;background:red}#g>div{height:10px;background:blue}</style>"
        "<div id=g><div id=a style='grid-column:3'></div><div id=b style='grid-column:1'></div>"
        "<div id=c></div><div id=d style='grid-row:2;grid-column:3'></div><div id=e></div></div>",
        dense ? "row dense" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int x[] = {20,0,10,20,0}, sparse[] = {0,12,12,12,24}, packed[] = {0,0,0,12,12};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int i = 0; i < 5; ++i) {
            const sb_command *box = fill(view, ids[i]);
            if (box->x != x[i] * z || box->y != (dense ? packed[i] : sparse[i]) * z)
                fprintf(stderr,"combined %s dense %d zoom %d: %d,%d expected %d,%d\n",ids[i],dense,z,
                        box->x,box->y,x[i] * z,(dense ? packed[i] : sparse[i]) * z);
            assert(box->x == x[i] * z && box->y == (dense ? packed[i] : sparse[i]) * z);
        }
    }
    sb_view_destroy(view);
}

static void slot_skips_reserved(int dense) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px 10px 10px;"
        "grid-auto-flow:%s;row-gap:2px;background:red}#g>div{height:10px;background:blue}</style>"
        "<div id=g><div id=a style='grid-column:2'></div>"
        "<div id=b style='grid-row:1;grid-column:2'></div>"
        "<div id=c style='grid-row:2;grid-column:2'></div><div id=d></div>"
        "<div id=e style='grid-column:1'></div></div>", dense ? "row dense" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int x_sparse[] = {10,10,10,20,0}, y_sparse[] = {24,0,12,24,36};
    const int x_dense[] = {10,10,10,0,0}, y_dense[] = {24,0,12,0,12};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int i = 0; i < 5; ++i) {
            const sb_command *box = fill(view, ids[i]);
            int x = dense ? x_dense[i] : x_sparse[i], y = dense ? y_dense[i] : y_sparse[i];
            assert(box->x == x * z && box->y == y * z);
        }
    }
    sb_view_destroy(view);
}

/* Step 2 grows the implicit column range for row-locked items before
 * the auto-row cursor runs across all four unit-placement kinds. */
static void all_kinds(int dense) {
    char html[1536];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px 10px;"
        "grid-auto-columns:10px;grid-auto-flow:%s;row-gap:2px;background:red}"
        "#g>div{height:10px;background:blue}</style><div id=g>"
        "<div id=a></div><div id=b style='grid-row:1'></div>"
        "<div id=c style='grid-row:1;grid-column:1'></div><div id=d style='grid-row:1'></div>"
        "<div id=e style='grid-column:3'></div><div id=f></div>"
        "<div id=g2 style='grid-row:2;grid-column:2'></div>"
        "<div id=h style='grid-column:1'></div><div id=i></div></div>",
        dense ? "row dense" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int x[] = {0,10,0,20,20,0,10,0,10};
    const int sparse[] = {12,0,0,0,12,24,12,36,36}, packed[] = {12,0,0,0,12,24,12,36,24};
    const char *ids[] = {"a","b","c","d","e","f","g2","h","i"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"g")->w == 30 * z);
        for (int j = 0; j < 9; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int y = dense ? packed[j] : sparse[j];
            if (box->x != x[j] * z || box->y != y * z)
                fprintf(stderr,"all kinds %s dense %d z %d: %d,%d expected %d,%d\n",
                        ids[j],dense,z,box->x,box->y,x[j] * z,y * z);
            assert(box->x == x[j] * z && box->y == y * z);
        }
    }
    sb_view_destroy(view);
}

static void mixed_locks_without_definite(int dense) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px 10px;"
        "grid-auto-flow:%s;row-gap:2px;background:red}#g>div{height:10px;background:blue}</style>"
        "<div id=g><div id=a style='grid-row:1'></div><div id=b style='grid-column:2'></div>"
        "<div id=c></div></div>", dense ? "row dense" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"a")->x == 0 && fill(view,"a")->y == 0);
        assert(fill(view,"b")->x == 10 * z && fill(view,"b")->y == 0);
        assert(fill(view,"c")->x == 0 && fill(view,"c")->y == 12 * z);
    }
    sb_view_destroy(view);
}

static void eight_columns(void) {
    const char html[] =
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px 10px;"
        "grid-auto-columns:10px;row-gap:2px;background:red}#g>div{height:10px;background:blue}</style>"
        "<div id=g><div id=auto></div><div id=fixed style='grid-row:1;grid-column:1'></div>"
        "<div style='grid-row:1'></div><div style='grid-row:1'></div><div style='grid-row:1'></div>"
        "<div style='grid-row:1'></div><div style='grid-row:1'></div><div style='grid-row:1'></div>"
        "<div id=last style='grid-row:1'></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"g")->w == 80 * z && fill(view,"last")->x == 70 * z && fill(view,"last")->y == 0);
        assert(fill(view,"auto")->x == 0 && fill(view,"auto")->y == 12 * z);
    }
    sb_view_destroy(view);
}

static void definite_spans(int dense) {
    char html[1536];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px 10px 10px;"
        "grid-auto-rows:10px;grid-auto-flow:%s;column-gap:2px;row-gap:3px;background:red}"
        "#g>div{background:blue}</style><div id=g><div id=a></div>"
        "<div id=b style='grid-row:1/3;grid-column:2/4'></div>"
        "<div id=c style='grid-row:2'></div><div id=d style='grid-column:3'></div>"
        "<div id=e></div><div id=f style='grid-row:2;grid-column:3'></div></div>",
        dense ? "row dense" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int x[] = {0,12,0,24,0,24}, sparse[] = {0,0,13,26,39,13}, packed[] = {0,0,13,26,26,13};
    const int w[] = {10,22,10,10,10,10}, h[] = {10,23,10,10,10,10};
    const char *ids[] = {"a","b","c","d","e","f"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 6; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int y = dense ? packed[j] : sparse[j];
            if (box->x != x[j] * z || box->y != y * z || box->w != w[j] * z || box->h != h[j] * z)
                fprintf(stderr,"definite span %s dense %d z %d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        ids[j],dense,z,box->x,box->y,box->w,box->h,x[j]*z,y*z,w[j]*z,h[j]*z);
            assert(box->x == x[j] * z && box->y == y * z && box->w == w[j] * z && box->h == h[j] * z);
        }
        assert(fill(view,"g")->w == 34 * z && fill(view,"g")->h == (dense ? 36 : 49) * z);
    }
    sb_view_destroy(view);
}

static void spanning_content_rows(void) {
    const char html[] =
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px 10px 10px;"
        "row-gap:4px;column-gap:2px;background:red}#g>div{background:blue}</style>"
        "<div id=g><div id=a style='height:10px'></div>"
        "<div id=b style='grid-row:1/3;grid-column:2/4;height:100px'></div>"
        "<div id=c style='height:20px'></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"g")->h == 100 * z);
        assert(fill(view,"a")->x == 0 && fill(view,"a")->y == 0 && fill(view,"a")->h == 10 * z);
        assert(fill(view,"b")->x == 12 * z && fill(view,"b")->w == 22 * z && fill(view,"b")->h == 100 * z);
        assert(fill(view,"c")->x == 0 && fill(view,"c")->y == 47 * z && fill(view,"c")->h == 20 * z);
    }
    sb_view_destroy(view);
}

static void automatic_spans(int dense) {
    char html[1536];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px 10px 10px;"
        "grid-auto-rows:10px;grid-auto-flow:%s;column-gap:2px;row-gap:3px;background:red}"
        "#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-column:span 2'></div><div id=b style='grid-row:1;grid-column:2'></div>"
        "<div id=c></div><div id=d style='grid-column:span 2'></div>"
        "<div id=e style='grid-row:2;grid-column:3'></div><div id=f></div></div>",
        dense ? "row dense" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int xs[] = {0,12,0,12,24,0}, xd[] = {0,12,0,0,24,24};
    const int ys[] = {13,0,26,26,13,39}, yd[] = {13,0,0,26,13,0};
    const int widths[] = {22,10,10,22,10,10};
    const char *ids[] = {"a","b","c","d","e","f"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 6; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int x = dense ? xd[j] : xs[j], y = dense ? yd[j] : ys[j];
            if (box->x != x * z || box->y != y * z || box->w != widths[j] * z || box->h != 10 * z)
                fprintf(stderr,"auto span %s dense %d z %d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        ids[j],dense,z,box->x,box->y,box->w,box->h,x*z,y*z,widths[j]*z,10*z);
            assert(box->x == x * z && box->y == y * z && box->w == widths[j] * z && box->h == 10 * z);
        }
        assert(fill(view,"g")->w == 34 * z && fill(view,"g")->h == (dense ? 36 : 49) * z);
    }
    sb_view_destroy(view);
}

static void automatic_spans_only(int dense) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px 10px 10px;"
        "grid-auto-rows:10px;grid-auto-flow:%s;column-gap:2px;row-gap:3px;background:red}"
        "#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-column:span 2'></div><div id=b style='grid-column:span 2'></div>"
        "<div id=c></div></div>", dense ? "row dense" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"a")->x == 0 && fill(view,"a")->y == 0 && fill(view,"a")->w == 22 * z);
        assert(fill(view,"b")->x == 0 && fill(view,"b")->y == 13 * z && fill(view,"b")->w == 22 * z);
        assert(fill(view,"c")->x == 24 * z && fill(view,"c")->y == (dense ? 0 : 13) * z);
        assert(fill(view,"g")->h == 23 * z);
    }
    sb_view_destroy(view);
}

static void automatic_span_implicit_columns(void) {
    const char html[] =
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-template-columns:10px;"
        "grid-auto-columns:10px;grid-auto-rows:10px;column-gap:2px;row-gap:3px;background:red}"
        "#g>div{background:blue}</style><div id=g><div id=a style='grid-column:span 3'></div>"
        "<div id=b></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"g")->w == 34 * z && fill(view,"g")->h == 23 * z);
        assert(fill(view,"a")->x == 0 && fill(view,"a")->y == 0 && fill(view,"a")->w == 34 * z);
        assert(fill(view,"b")->x == 0 && fill(view,"b")->y == 13 * z);
    }
    sb_view_destroy(view);
}

/* An explicit zero minimum keeps long content from setting the flexible
 * track floor. Track sizes and positions are Chrome measurements. */
static void flexible_columns(int repeat, int text, int definite) {
    char html[1200];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:%s;grid-auto-rows:10px;"
        "column-gap:4px;background:red}#g>div{background:blue;%s}</style>"
        "<div id=g><div id=a>%s</div><div id=b style='%s'></div><div id=c></div></div>",
        repeat ? "repeat(3,1fr)" : "1fr 1fr 1fr", text ? "min-width:0" : "",
        text ? "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" : "",
        definite ? "grid-column:2/4;grid-row:1" : "grid-column:span 2");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    const int viewport[] = {98,158,308}, track[] = {30,50,100};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100) && !sb_view_layout(view, viewport[v] * z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        if (a->w != track[v] * z || b->x != (track[v] + 4) * z || b->w != (track[v] * 2 + 4) * z ||
            c->x != 0 || c->y != 10 * z)
            fprintf(stderr,"flex repeat %d text %d viewport %d z%d: a %d, b %d/%d, c %d,%d\n",
                    repeat,text,viewport[v],z,a->w,b->x,b->w,c->x,c->y);
        assert(a->w == track[v] * z && b->x == (track[v] + 4) * z &&
               b->w == (track[v] * 2 + 4) * z && c->x == 0 && c->y == 10 * z);
    }
    sb_view_destroy(view);
}

static sb_metrics scaled_measure(void *context, int size, const char *text) {
    (void)context; return (sb_metrics){(int)strlen(text) * size / 2, size, 0};
}
/* A singleton's automatic minimum freezes the first 1fr track at its
 * 200px min-content size; zero min-width or hidden overflow releases it. */
static void flexible_minimum(int mode) {
    char html[1200];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:repeat(3,1fr);"
        "grid-auto-rows:10px;column-gap:4px;font-size:10px;line-height:10px;background:red;%s}"
        "#g>div{background:blue}</style><div id=g>"
        "<div id=a style='%s'>WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=b style='grid-column:span 2'></div><div id=c></div></div>",
        mode == 4 ? "overflow:clip" : mode == 5 ? "overflow:hidden" : "",
        mode == 1 ? "min-width:0" : mode == 2 ? "overflow:hidden" : mode == 3 ? "overflow:clip" :
        mode >= 4 ? "overflow:inherit" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    const int viewport[] = {98,158,308}, flexible[] = {30,50,100}, later[] = {0,0,50};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100) && !sb_view_layout(view, viewport[v] * z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        bool released = mode == 1 || mode == 2 || mode == 5;
        int first = released ? flexible[v] : 200, other = released ? flexible[v] : later[v];
        if (a->w != first * z || b->x != (first + 4) * z || b->w != (other * 2 + 4) * z ||
            c->x != 0 || c->y != 10 * z)
            fprintf(stderr,"flex min mode%d viewport%d z%d: a %d b %d/%d c %d,%d expected %d %d/%d\n",
                    mode,viewport[v],z,a->w,b->x,b->w,c->x,c->y,first*z,(first+4)*z,(other*2+4)*z);
        assert(a->w == first * z && b->x == (first + 4) * z && b->w == (other * 2 + 4) * z &&
               c->x == 0 && c->y == 10 * z);
    }
    sb_view_destroy(view);
}

static void flexible_unequal(int mode, int first_double) {
    char html[1200];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:%s;"
        "grid-auto-rows:10px;column-gap:4px;font-size:10px;line-height:10px;background:red}"
        "#g>div{background:blue}</style><div id=g>"
        "<div id=a style='%s'>WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=b style='grid-column:span 2'></div><div id=c></div></div>",
        first_double ? "2fr 1fr 1fr" : "1fr 2fr 1fr",
        mode == 1 ? "min-width:0" : mode == 2 ? "overflow:hidden" : mode == 3 ? "overflow:clip" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    const int viewport[] = {108,208,508}, flexible[] = {25,50,125}, later[] = {0,0,300};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100) && !sb_view_layout(view, viewport[v] * z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        bool released = mode == 1 || mode == 2;
        int first = released ? flexible[v] * (first_double ? 2 : 1) :
                    first_double && v == 2 ? 250 : 200;
        int rest = released ? flexible[v] * (first_double ? 2 : 3) :
                   first_double && v == 2 ? 250 : later[v];
        if (a->w != first * z || b->x != (first + 4) * z || b->w != (rest + 4) * z ||
            c->x != 0 || c->y != 10 * z)
            fprintf(stderr,"unequal min mode%d viewport%d z%d: a %d b %d/%d c %d,%d expected %d %d/%d\n",
                    mode,viewport[v],z,a->w,b->x,b->w,c->x,c->y,first*z,(first+4)*z,(rest+4)*z);
        assert(a->w == first * z && b->x == (first + 4) * z && b->w == (rest + 4) * z &&
               c->x == 0 && c->y == 10 * z);
    }
    sb_view_destroy(view);
}

static void column_flow_spans(int automatic, int dense, int auto_columns) {
    const char *definite =
        "<div id=a></div><a id=b href=target style='display:block;background:blue;grid-column:1;grid-row:2/4'></a>"
        "<div id=c style='grid-column:2'></div><div id=d style='grid-row:3'></div>"
        "<div id=e></div><div id=f style='grid-column:2;grid-row:3'></div>";
    const char *auto_span =
        "<div id=a style='grid-row:span 2'></div><div id=b style='grid-column:1;grid-row:2'></div>"
        "<div id=c></div><div id=d style='grid-row:span 2'></div>"
        "<div id=e style='grid-column:2;grid-row:3'></div><div id=f></div>";
    char html[1536];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-rows:10px 10px 10px;grid-auto-columns:%s;column-gap:3px;"
        "row-gap:2px;background:red}#g>div{background:blue;%s}</style><div id=g>%s</div>",
        dense ? "column dense" : "column", auto_columns ? "auto" : "10px",
        auto_columns ? "width:10px" : "", automatic ? auto_span : definite);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int def_xs[] = {0,0,13,26,39,13}, def_ys[] = {0,12,0,24,0,24};
    const int def_xd[] = {0,0,13,26,13,13}, def_yd[] = {0,12,0,24,12,24};
    const int auto_xs[] = {13,0,26,26,13,39}, auto_ys[] = {0,12,0,12,24,0};
    const int auto_xd[] = {13,0,0,26,13,0}, auto_yd[] = {0,12,0,0,24,24};
    const char *ids[] = {"a","b","c","d","e","f"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 6; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int x = automatic ? (dense ? auto_xd[j] : auto_xs[j]) : (dense ? def_xd[j] : def_xs[j]);
            int y = automatic ? (dense ? auto_yd[j] : auto_ys[j]) : (dense ? def_yd[j] : def_ys[j]);
            int height = automatic ? (j == 0 || j == 3 ? 22 : 10) : (j == 1 ? 22 : 10);
            if (box->x != x*z || box->y != y*z || box->w != 10*z || box->h != height*z)
                fprintf(stderr,"column span %s auto%d dense%d z%d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        ids[j],automatic,dense,z,box->x,box->y,box->w,box->h,x*z,y*z,10*z,height*z);
            assert(box->x == x*z && box->y == y*z && box->w == 10*z && box->h == height*z);
        }
        assert(fill(view,"g")->w == (dense ? 36 : 49)*z && fill(view,"g")->h == 34*z);
        if (!automatic) {
            size_t hit = sb_view_link_at(view, 5*z, 13*z);
            assert(hit && !strcmp(sb_view_link_href(view, hit), "target"));
            assert(!sb_view_link_at(view, 5*z, 11*z));
        }
    }
    sb_view_destroy(view);
}

static void column_pure_spans(int dense, int implicit) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-rows:%s;grid-auto-rows:10px;grid-auto-columns:10px;"
        "column-gap:3px;row-gap:2px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span %d'></div><div id=b%s></div>%s</div>",
        dense ? "column dense" : "column", implicit ? "10px" : "10px 10px 10px",
        implicit ? 3 : 2, implicit ? "" : " style='grid-row:span 2'", implicit ? "" : "<div id=c></div>");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"g")->w == 23*z && fill(view,"g")->h == 34*z);
        assert(fill(view,"a")->x == 0 && fill(view,"a")->y == 0 &&
               fill(view,"a")->h == (implicit ? 34 : 22)*z);
        assert(fill(view,"b")->x == 13*z && fill(view,"b")->y == 0);
        if (!implicit) assert(fill(view,"c")->x == (dense ? 0 : 13)*z && fill(view,"c")->y == 24*z);
    }
    sb_view_destroy(view);
}

static void column_eight_rows(void) {
    const char html[] =
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:column;"
        "grid-template-rows:repeat(8,10px);grid-auto-columns:10px;column-gap:3px;row-gap:2px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 8'></div><div id=b></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"g")->w == 23*z && fill(view,"g")->h == 94*z);
        assert(fill(view,"a")->x == 0 && fill(view,"a")->y == 0 && fill(view,"a")->h == 94*z);
        assert(fill(view,"b")->x == 13*z && fill(view,"b")->y == 0);
    }
    sb_view_destroy(view);
}

static void column_flow_rectangles(int dense, int late, int implicit) {
    const char *span = "<div id=b style='grid-column:1/3;grid-row:2/4'></div>";
    char html[1536];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-rows:10px 10px 10px;grid-template-columns:%s;"
        "grid-auto-columns:10px;column-gap:3px;row-gap:2px;background:red}"
        "#g>div{background:blue}</style><div id=g><div id=a></div>%s"
        "<div id=c style='grid-column:2'></div><div id=d style='grid-row:3'></div>"
        "<div id=e></div><div id=f style='grid-column:2;grid-row:3'></div>%s</div>",
        dense ? "column dense" : "column", implicit ? "10px" : "10px 10px 10px",
        late ? "" : span, late ? span : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int xs[] = {0,0,13,26,39,13}, xd[] = {0,0,13,26,26,13};
    const int y[] = {0,12,0,24,0,24}, widths[] = {10,23,10,10,10,10}, heights[] = {10,22,10,10,10,10};
    const char *ids[] = {"a","b","c","d","e","f"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 6; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int x = dense ? xd[j] : xs[j];
            if (box->x != x*z || box->y != y[j]*z || box->w != widths[j]*z || box->h != heights[j]*z)
                fprintf(stderr,"rectangle %s dense%d late%d z%d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        ids[j],dense,late,z,box->x,box->y,box->w,box->h,x*z,y[j]*z,widths[j]*z,heights[j]*z);
            assert(box->x == x*z && box->y == y[j]*z && box->w == widths[j]*z && box->h == heights[j]*z);
        }
        assert(fill(view,"g")->w == (dense ? 36 : 49)*z && fill(view,"g")->h == 34*z);
    }
    sb_view_destroy(view);
}

static void column_flow_units(int reverse, int dense) {
    const char *a = "<div id=a></div>";
    const char *b = "<div id=b style='grid-column:1;grid-row:1'></div>";
    const char *c = "<div id=c></div>";
    const char *d = "<div id=d style='grid-column:2;grid-row:2'></div>";
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-rows:10px 10px 10px;grid-auto-columns:10px;column-gap:3px;"
        "row-gap:2px;background:red}#g>div{background:blue}</style><div id=g>%s%s%s%s</div>",
        dense ? "column dense" : "column", reverse ? d : a, reverse ? c : b,
        reverse ? b : c, reverse ? a : d);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        const sb_command *ca = fill(view,"a"), *cb = fill(view,"b"), *cc = fill(view,"c"), *cd = fill(view,"d");
        if (ca->x != 0 || ca->y != (reverse ? 24 : 12)*z || cb->x != 0 || cb->y != 0 ||
            cc->x != 0 || cc->y != (reverse ? 12 : 24)*z || cd->x != 13*z || cd->y != 12*z)
            fprintf(stderr,"column units reverse%d dense%d z%d: a %d,%d b %d,%d c %d,%d d %d,%d\n",
                    reverse,dense,z,ca->x,ca->y,cb->x,cb->y,cc->x,cc->y,cd->x,cd->y);
        assert(ca->x == 0 && ca->y == (reverse ? 24 : 12)*z && cb->x == 0 && cb->y == 0);
        assert(cc->x == 0 && cc->y == (reverse ? 12 : 24)*z && cd->x == 13*z && cd->y == 12*z);
        assert(fill(view,"g")->w == 23*z && fill(view,"g")->h == 34*z);
    }
    sb_view_destroy(view);
}

static void column_flow_units_all(int dense) {
    char html[1536];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-rows:10px 10px;grid-auto-rows:10px;grid-auto-columns:10px;"
        "column-gap:3px;row-gap:2px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a></div><div id=b style='grid-column:1'></div>"
        "<div id=c style='grid-column:1;grid-row:1'></div><div id=d style='grid-column:1'></div>"
        "<div id=e style='grid-row:3'></div><div id=f></div>"
        "<div id=g2 style='grid-column:2;grid-row:2'></div><div id=h style='grid-row:1'></div>"
        "<div id=i></div></div>", dense ? "column dense" : "column");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int xs[] = {13,0,0,0,13,26,13,39,39}, xd[] = {13,0,0,0,13,26,13,39,26};
    const int y[] = {0,12,0,24,24,0,12,0,12};
    const char *ids[] = {"a","b","c","d","e","f","g2","h","i"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"g")->w == 49*z && fill(view,"g")->h == 34*z);
        for (int j = 0; j < 9; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int x = dense ? xd[j] : xs[j];
            if (box->x != x*z || box->y != y[j]*z)
                fprintf(stderr,"column all %s dense%d z%d: %d,%d expected %d,%d\n",
                        ids[j],dense,z,box->x,box->y,x*z,y[j]*z);
            assert(box->x == x*z && box->y == y[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void locked_auto_spans(int transpose, int dense) {
    const char *row_items =
        "<div id=a></div><div id=b style='grid-row:1;grid-column:span 2'></div>"
        "<div id=c style='grid-row:1;grid-column:2'></div><div id=d style='grid-column:4'></div>"
        "<div id=e></div><div id=f style='grid-row:2;grid-column:3'></div>"
        "<div id=g2 style='grid-column:1'></div><div id=h></div>";
    const char *column_items =
        "<div id=a></div><div id=b style='grid-column:1;grid-row:span 2'></div>"
        "<div id=c style='grid-column:1;grid-row:2'></div><div id=d style='grid-row:4'></div>"
        "<div id=e></div><div id=f style='grid-column:2;grid-row:3'></div>"
        "<div id=g2 style='grid-row:1'></div><div id=h></div>";
    char html[1800];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:10px 10px 10px;grid-auto-columns:10px;grid-auto-rows:10px;"
        "column-gap:%dpx;row-gap:%dpx;background:red}#g>div{background:blue}</style><div id=g>%s</div>",
        transpose ? (dense ? "column dense" : "column") : (dense ? "row dense" : "row"),
        transpose ? "rows" : "columns", transpose ? 3 : 2, transpose ? 2 : 3,
        transpose ? column_items : row_items);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int xs[] = {0,24,12,36,0,24,0,12}, sparse[] = {0,0,0,13,26,13,39,39};
    const int packed[] = {0,0,0,13,13,13,26,13};
    const char *ids[] = {"a","b","c","d","e","f","g2","h"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 8; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int minor = xs[j], major = dense ? packed[j] : sparse[j];
            int x = transpose ? major : minor, y = transpose ? minor : major;
            int w = !transpose && j == 1 ? 22 : 10, h = transpose && j == 1 ? 22 : 10;
            if (box->x != x*z || box->y != y*z || box->w != w*z || box->h != h*z)
                fprintf(stderr,"locked span %s t%d dense%d z%d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        ids[j],transpose,dense,z,box->x,box->y,box->w,box->h,x*z,y*z,w*z,h*z);
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
        assert(fill(view,"g")->w == (transpose ? (dense ? 36 : 49) : 46)*z);
        assert(fill(view,"g")->h == (transpose ? 46 : (dense ? 36 : 49))*z);
    }
    sb_view_destroy(view);
}

/* A locked span leaves a hole before the sparse cursor. Dense placement
 * fills the hole; sparse grows another implicit minor track. */
static void locked_span_hole(int transpose, int dense) {
    const char *row_items = "<div id=a style='grid-row:1;grid-column:span 2'></div>"
        "<div id=b style='grid-row:1;grid-column:2'></div><div id=c style='grid-row:1'></div><div id=d></div>";
    const char *column_items = "<div id=a style='grid-column:1;grid-row:span 2'></div>"
        "<div id=b style='grid-column:1;grid-row:2'></div><div id=c style='grid-column:1'></div><div id=d></div>";
    char html[1200];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:10px 10px 10px;grid-auto-columns:10px;grid-auto-rows:10px;"
        "column-gap:%dpx;row-gap:%dpx;background:red}#g>div{background:blue}</style><div id=g>%s</div>",
        transpose ? (dense ? "column dense" : "column") : (dense ? "row dense" : "row"),
        transpose ? "rows" : "columns", transpose ? 3 : 2, transpose ? 2 : 3,
        transpose ? column_items : row_items);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int minor[] = {24,12,0,0}, sparse_minor[] = {24,12,48,0};
    const int dense_major[] = {0,0,0,13}, sparse_major[] = {0,0,0,0};
    const char *ids[] = {"a","b","c","d"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 4; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int m = dense ? minor[j] : sparse_minor[j], M = dense ? dense_major[j] : sparse_major[j];
            int x = transpose ? M : m, y = transpose ? m : M;
            int w = !transpose && j == 0 ? 22 : 10, h = transpose && j == 0 ? 22 : 10;
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
        assert(fill(view,"g")->w == (transpose ? (dense ? 23 : 10) : (dense ? 46 : 58))*z);
        assert(fill(view,"g")->h == (transpose ? (dense ? 46 : 58) : (dense ? 23 : 10))*z);
    }
    sb_view_destroy(view);
}

static void locked_span_eight(int transpose) {
    char html[1200];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:repeat(8,10px);grid-auto-columns:10px;grid-auto-rows:10px;"
        "column-gap:%dpx;row-gap:%dpx;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='%s'></div><div id=b></div></div>",
        transpose ? "column" : "row", transpose ? "rows" : "columns", transpose ? 3 : 2, transpose ? 2 : 3,
        transpose ? "grid-column:1;grid-row:span 8" : "grid-row:1;grid-column:span 8");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"g")->w == (transpose ? 23 : 94)*z && fill(view,"g")->h == (transpose ? 94 : 23)*z);
        assert(fill(view,"a")->w == (transpose ? 10 : 94)*z && fill(view,"a")->h == (transpose ? 94 : 10)*z);
        assert(fill(view,"b")->x == (transpose ? 13 : 0)*z && fill(view,"b")->y == (transpose ? 0 : 13)*z);
    }
    sb_view_destroy(view);
}

static void definite_minor_spans(int transpose, int dense) {
    const char *row_items =
        "<div id=a></div><div id=b style='grid-column:2/span 2'></div>"
        "<div id=c style='grid-row:1;grid-column:3'></div>"
        "<div id=d style='grid-row:2;grid-column:2'></div><div id=e></div>"
        "<div id=f style='grid-column:1/span 2'></div><div id=g2></div>";
    const char *column_items =
        "<div id=a></div><div id=b style='grid-row:2/span 2'></div>"
        "<div id=c style='grid-column:1;grid-row:3'></div>"
        "<div id=d style='grid-column:2;grid-row:2'></div><div id=e></div>"
        "<div id=f style='grid-row:1/span 2'></div><div id=g2></div>";
    char html[1600];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:10px 10px 10px;grid-auto-columns:10px;grid-auto-rows:10px;"
        "column-gap:%dpx;row-gap:%dpx;background:red}#g>div{background:blue}</style><div id=g>%s</div>",
        transpose ? (dense ? "column dense" : "column") : (dense ? "row dense" : "row"),
        transpose ? "rows" : "columns", transpose ? 3 : 2, transpose ? 2 : 3,
        transpose ? column_items : row_items);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int sparse_minor[] = {0,12,24,12,0,0,24}, sparse_major[] = {0,26,0,13,39,52,52};
    const int dense_minor[] = {0,12,24,12,12,0,0}, dense_major[] = {0,26,0,13,0,39,13};
    const char *ids[] = {"a","b","c","d","e","f","g2"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 7; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int m = dense ? dense_minor[j] : sparse_minor[j], M = dense ? dense_major[j] : sparse_major[j];
            int x = transpose ? M : m, y = transpose ? m : M;
            int wide = j == 1 || j == 5, w = !transpose && wide ? 22 : 10, h = transpose && wide ? 22 : 10;
            if (box->x != x*z || box->y != y*z || box->w != w*z || box->h != h*z)
                fprintf(stderr,"minor span %s t%d dense%d z%d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        ids[j],transpose,dense,z,box->x,box->y,box->w,box->h,x*z,y*z,w*z,h*z);
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
        assert(fill(view,"g")->w == (transpose ? (dense ? 49 : 62) : 34)*z);
        assert(fill(view,"g")->h == (transpose ? 34 : (dense ? 49 : 62))*z);
    }
    sb_view_destroy(view);
}

/* A definite minor span can create fixed implicit tracks before the
 * auto-placement cursor searches around fully definite occupied cells. */
static void definite_minor_extension(int transpose, int dense) {
    const char *row_items = "<div id=a style='grid-column:3/span 2'></div><div id=b></div>"
        "<div id=c style='grid-column:1/span 2'></div><div id=d style='grid-row:2;grid-column:1'></div>";
    const char *column_items = "<div id=a style='grid-row:3/span 2'></div><div id=b></div>"
        "<div id=c style='grid-row:1/span 2'></div><div id=d style='grid-column:2;grid-row:1'></div>";
    char html[1200];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:10px 10px;grid-auto-columns:10px;grid-auto-rows:10px;"
        "column-gap:%dpx;row-gap:%dpx;background:red}#g>div{background:blue}</style><div id=g>%s</div>",
        transpose ? (dense ? "column dense" : "column") : (dense ? "row dense" : "row"),
        transpose ? "rows" : "columns", transpose ? 3 : 2, transpose ? 2 : 3,
        transpose ? column_items : row_items);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int sparse_minor[] = {24,12,0,0}, sparse_major[] = {0,13,26,13};
    const int dense_minor[] = {24,0,0,0}, dense_major[] = {0,0,26,13};
    const char *ids[] = {"a","b","c","d"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 4; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int m = dense ? dense_minor[j] : sparse_minor[j], M = dense ? dense_major[j] : sparse_major[j];
            int x = transpose ? M : m, y = transpose ? m : M;
            int wide = j == 0 || j == 2, w = !transpose && wide ? 22 : 10, h = transpose && wide ? 22 : 10;
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
        assert(fill(view,"g")->w == (transpose ? 36 : 46)*z && fill(view,"g")->h == (transpose ? 46 : 36)*z);
    }
    sb_view_destroy(view);
}

/* The last supported major-axis line remains addressable when every
 * earlier line is occupied by a fully definite two-track span. */
static void definite_minor_major_boundary(int transpose) {
    char html[32768];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:1px 1px;grid-auto-columns:1px;grid-auto-rows:1px;background:red}"
        "#g>div{background:blue}</style><div id=g>",
        transpose ? "column" : "row", transpose ? "rows" : "columns");
    assert(n > 0 && (size_t)n < sizeof html); size_t used = (size_t)n;
    for (int i = 1; i < 256; ++i) {
        n = snprintf(html + used, sizeof html - used,
                     transpose ? "<div style='grid-column:%d;grid-row:1/span 2'></div>" :
                                 "<div style='grid-row:%d;grid-column:1/span 2'></div>", i);
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    n = snprintf(html + used, sizeof html - used,
                 transpose ? "<div id=last style='grid-row:1/span 2'></div></div>" :
                             "<div id=last style='grid-column:1/span 2'></div></div>");
    assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 320));
    assert(fill(view,"last")->x == (transpose ? 255 : 0) && fill(view,"last")->y == (transpose ? 0 : 255));
    assert(fill(view,"last")->w == (transpose ? 1 : 2) && fill(view,"last")->h == (transpose ? 2 : 1));
    sb_view_destroy(view);
}

static void automatic_major_spans(int transpose, int dense) {
    const char *row_items =
        "<div id=a style='grid-row:span 2;grid-column:span 2'></div>"
        "<div id=b style='grid-row:2;grid-column:3'></div>"
        "<div id=c style='grid-row:span 2;grid-column:3'></div><div id=d></div>"
        "<div id=e style='grid-row:span 2'></div><div id=f style='grid-row:4;grid-column:2'></div>"
        "<div id=g2></div>";
    const char *column_items =
        "<div id=a style='grid-column:span 2;grid-row:span 2'></div>"
        "<div id=b style='grid-column:2;grid-row:3'></div>"
        "<div id=c style='grid-column:span 2;grid-row:3'></div><div id=d></div>"
        "<div id=e style='grid-column:span 2'></div><div id=f style='grid-column:4;grid-row:2'></div>"
        "<div id=g2></div>";
    char html[1500];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:10px 10px 10px;grid-auto-columns:10px;grid-auto-rows:10px;"
        "column-gap:%dpx;row-gap:%dpx;background:red}#g>div{background:blue}</style><div id=g>%s</div>",
        transpose ? (dense ? "column dense" : "column") : (dense ? "row dense" : "row"),
        transpose ? "rows" : "columns", transpose ? 3 : 2, transpose ? 2 : 3,
        transpose ? column_items : row_items);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int sparse_minor[] = {0,24,24,0,0,12,12}, sparse_major[] = {0,13,26,39,52,39,52};
    const int dense_minor[] = {0,24,24,24,0,12,12}, dense_major[] = {0,13,26,0,26,39,26};
    const char *ids[] = {"a","b","c","d","e","f","g2"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 7; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int m = dense ? dense_minor[j] : sparse_minor[j], M = dense ? dense_major[j] : sparse_major[j];
            int x = transpose ? M : m, y = transpose ? m : M;
            int minor_size = j == 0 ? 22 : 10, major_size = (j == 0 || j == 2 || j == 4) ? 23 : 10;
            int w = transpose ? major_size : minor_size, h = transpose ? minor_size : major_size;
            if (box->x != x*z || box->y != y*z || box->w != w*z || box->h != h*z)
                fprintf(stderr,"major span %s t%d dense%d z%d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        ids[j],transpose,dense,z,box->x,box->y,box->w,box->h,x*z,y*z,w*z,h*z);
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
        assert(fill(view,"g")->w == (transpose ? (dense ? 49 : 75) : 34)*z);
        assert(fill(view,"g")->h == (transpose ? 34 : (dense ? 49 : 75))*z);
    }
    sb_view_destroy(view);
}

static void automatic_major_only(int transpose, int dense) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:10px 10px;grid-auto-columns:10px;grid-auto-rows:10px;"
        "column-gap:%dpx;row-gap:%dpx;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-%s:span 2'></div><div id=b></div>"
        "<div id=c style='grid-%s:span 2'></div><div id=d></div></div>",
        transpose ? (dense ? "column dense" : "column") : (dense ? "row dense" : "row"),
        transpose ? "rows" : "columns", transpose ? 3 : 2, transpose ? 2 : 3,
        transpose ? "column" : "row", transpose ? "column" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int minor[] = {0,12,12,0}, major[] = {0,0,13,26};
    const char *ids[] = {"a","b","c","d"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 4; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int x = transpose ? major[j] : minor[j], y = transpose ? minor[j] : major[j];
            int big = j == 0 || j == 2, w = transpose && big ? 23 : 10, h = !transpose && big ? 23 : 10;
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
        assert(fill(view,"g")->w == (transpose ? 36 : 22)*z && fill(view,"g")->h == (transpose ? 22 : 36)*z);
    }
    sb_view_destroy(view);
}

/* Two-track automatic major spans can end exactly at the 256-line bound. */
static void automatic_major_boundary(int transpose) {
    char html[32768];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:1px 1px;grid-auto-columns:1px;grid-auto-rows:1px;background:red}"
        "#g>div{background:blue}</style><div id=g>",
        transpose ? "column" : "row", transpose ? "rows" : "columns");
    assert(n > 0 && (size_t)n < sizeof html); size_t used = (size_t)n;
    for (int i = 1; i < 255; ++i) {
        n = snprintf(html + used, sizeof html - used,
                     transpose ? "<div style='grid-column:%d;grid-row:1/span 2'></div>" :
                                 "<div style='grid-row:%d;grid-column:1/span 2'></div>", i);
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    n = snprintf(html + used, sizeof html - used,
                 transpose ? "<div id=last style='grid-column:span 2;grid-row:1/span 2'></div></div>" :
                             "<div id=last style='grid-row:span 2;grid-column:1/span 2'></div></div>");
    assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 320));
    assert(fill(view,"last")->x == (transpose ? 254 : 0) && fill(view,"last")->y == (transpose ? 0 : 254));
    assert(fill(view,"last")->w == 2 && fill(view,"last")->h == 2);
    sb_view_destroy(view);
}

static void locked_major_spans(int transpose, int dense) {
    const char *row_items =
        "<div id=a style='grid-row:1/span 2;grid-column:span 2'></div>"
        "<div id=b style='grid-row:2;grid-column:2'></div><div id=c style='grid-row:1'></div><div id=d></div>"
        "<div id=e style='grid-row:3;grid-column:1'></div>"
        "<div id=f style='grid-row:2/span 2;grid-column:span 2'></div><div id=g2></div>";
    const char *column_items =
        "<div id=a style='grid-column:1/span 2;grid-row:span 2'></div>"
        "<div id=b style='grid-column:2;grid-row:2'></div><div id=c style='grid-column:1'></div><div id=d></div>"
        "<div id=e style='grid-column:3;grid-row:1'></div>"
        "<div id=f style='grid-column:2/span 2;grid-row:span 2'></div><div id=g2></div>";
    char html[1700];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:10px 10px 10px;grid-auto-columns:10px;grid-auto-rows:10px;"
        "column-gap:%dpx;row-gap:%dpx;background:red}#g>div{background:blue}</style><div id=g>%s</div>",
        transpose ? (dense ? "column dense" : "column") : (dense ? "row dense" : "row"),
        transpose ? "rows" : "columns", transpose ? 3 : 2, transpose ? 2 : 3,
        transpose ? column_items : row_items);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int sparse_minor[] = {24,12,48,0,0,48,12}, sparse_major[] = {0,13,0,0,26,13,0};
    const int dense_minor[] = {24,12,0,12,0,48,48}, dense_major[] = {0,13,0,0,26,13,0};
    const char *ids[] = {"a","b","c","d","e","f","g2"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 7; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int m = dense ? dense_minor[j] : sparse_minor[j], M = dense ? dense_major[j] : sparse_major[j];
            int x = transpose ? M : m, y = transpose ? m : M;
            int big = j == 0 || j == 5, minor_size = big ? 22 : 10, major_size = big ? 23 : 10;
            int w = transpose ? major_size : minor_size, h = transpose ? minor_size : major_size;
            if (box->x != x*z || box->y != y*z || box->w != w*z || box->h != h*z)
                fprintf(stderr,"locked major %s t%d dense%d z%d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        ids[j],transpose,dense,z,box->x,box->y,box->w,box->h,x*z,y*z,w*z,h*z);
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
        assert(fill(view,"g")->w == (transpose ? 36 : 70)*z && fill(view,"g")->h == (transpose ? 70 : 36)*z);
    }
    sb_view_destroy(view);
}
static void locked_major_start_line(int transpose, int dense) {
    const char *row_items = "<div id=a style='grid-row:1/span 2'></div>"
        "<div id=b style='grid-row:1;grid-column:1'></div><div id=c style='grid-row:2'></div><div id=d></div>";
    const char *column_items = "<div id=a style='grid-column:1/span 2'></div>"
        "<div id=b style='grid-column:1;grid-row:1'></div><div id=c style='grid-column:2'></div><div id=d></div>";
    char html[1200];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:10px 10px 10px;grid-auto-columns:10px;grid-auto-rows:10px;"
        "column-gap:%dpx;row-gap:%dpx;background:red}#g>div{background:blue}</style><div id=g>%s</div>",
        transpose ? (dense ? "column dense" : "column") : (dense ? "row dense" : "row"),
        transpose ? "rows" : "columns", transpose ? 3 : 2, transpose ? 2 : 3,
        transpose ? column_items : row_items);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int minor[] = {12,0,0,24}, major[] = {0,0,13,0};
    const char *ids[] = {"a","b","c","d"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 4; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int x = transpose ? major[j] : minor[j], y = transpose ? minor[j] : major[j];
            int w = transpose && j == 0 ? 23 : 10, h = !transpose && j == 0 ? 23 : 10;
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
    }
    sb_view_destroy(view);
}

static void locked_major_boundary(int transpose) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-%s:1px 1px;grid-auto-columns:1px;grid-auto-rows:1px;background:red}"
        "#g>div{background:blue}</style><div id=g><div id=a style='%s'></div><div id=b></div></div>",
        transpose ? "column" : "row", transpose ? "rows" : "columns",
        transpose ? "grid-column:255/span 2;grid-row:span 2" : "grid-row:255/span 2;grid-column:span 2");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"a")->x == (transpose ? 254 : 0)*z && fill(view,"a")->y == (transpose ? 0 : 254)*z);
        assert(fill(view,"a")->w == 2*z && fill(view,"a")->h == 2*z);
        assert(fill(view,"b")->x == 0 && fill(view,"b")->y == 0);
    }
    sb_view_destroy(view);
}

/* Chrome: two leading tracks on both axes, with repeating implicit
 * patterns. Auto placement begins at the start of the implicit grid. */
static void leading_both(int transpose, int dense) {
    const char *row_items =
        "<div id=a></div><div id=b style='grid-column:-5;grid-row:-5'></div>"
        "<div id=c style='grid-column:-4;grid-row:-4'></div><div id=d></div>"
        "<div id=e style='grid-column:span 2'></div><div id=f style='grid-column:2;grid-row:2'></div>"
        "<div id=g2></div>";
    const char *column_items =
        "<div id=a></div><div id=b style='grid-column:-5;grid-row:-5'></div>"
        "<div id=c style='grid-column:-4;grid-row:-4'></div><div id=d></div>"
        "<div id=e style='grid-row:span 2'></div><div id=f style='grid-column:2;grid-row:2'></div>"
        "<div id=g2></div>";
    char html[1800];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-columns:%s;grid-template-rows:%s;grid-auto-columns:%s;grid-auto-rows:%s;"
        "column-gap:%dpx;row-gap:%dpx;background:red}#g>div{background:blue}</style><div id=g>%s</div>",
        transpose ? (dense ? "column dense" : "column") : (dense ? "row dense" : "row"),
        transpose ? "10px 10px" : "10px 20px", transpose ? "10px 20px" : "10px 10px",
        transpose ? "6px 4px" : "7px 5px", transpose ? "7px 5px" : "6px 4px",
        transpose ? 3 : 2, transpose ? 2 : 3, transpose ? column_items : row_items);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int sm[] = {9,0,9,16,16,28,0}, sM[] = {0,0,9,0,9,29,16};
    const int dm[] = {9,0,9,16,16,28,28}, dM[] = {0,0,9,0,9,29,0};
    const int sw[] = {5,7,5,10,32,20,7}, sh[] = {6,6,4,6,4,10,10};
    const int dw[] = {5,7,5,10,32,20,20}, dh[] = {6,6,4,6,4,10,6};
    const char *ids[] = {"a","b","c","d","e","f","g2"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 7; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int m = dense ? dm[j] : sm[j], M = dense ? dM[j] : sM[j];
            int minor_size = dense ? dw[j] : sw[j], major_size = dense ? dh[j] : sh[j];
            int x = transpose ? M : m, y = transpose ? m : M;
            int w = transpose ? major_size : minor_size, h = transpose ? minor_size : major_size;
            if (box->x != x*z || box->y != y*z || box->w != w*z || box->h != h*z)
                fprintf(stderr,"leading %s t%d dense%d z%d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        ids[j],transpose,dense,z,box->x,box->y,box->w,box->h,x*z,y*z,w*z,h*z);
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
        assert(fill(view,"g")->w == (transpose ? 39 : 48)*z && fill(view,"g")->h == (transpose ? 48 : 39)*z);
    }
    sb_view_destroy(view);
}

static void leading_partial(int transpose, int dense) {
    const char *row_items = "<div id=a></div><div id=b style='grid-column:-4'></div>"
        "<div id=c style='grid-row:-4'></div><div id=d style='grid-column:1;grid-row:1'></div><div id=e></div>";
    const char *column_items = "<div id=a></div><div id=b style='grid-row:-4'></div>"
        "<div id=c style='grid-column:-4'></div><div id=d style='grid-column:1;grid-row:1'></div><div id=e></div>";
    char html[1500];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-columns:%s;grid-template-rows:%s;grid-auto-columns:%s;grid-auto-rows:%s;"
        "column-gap:%dpx;row-gap:%dpx;background:red}#g>div{background:blue}</style><div id=g>%s</div>",
        transpose ? (dense ? "column dense" : "column") : (dense ? "row dense" : "row"),
        transpose ? "10px 10px" : "10px 20px", transpose ? "10px 20px" : "10px 10px",
        transpose ? "6px 4px" : "7px 5px", transpose ? "7px 5px" : "6px 4px",
        transpose ? 3 : 2, transpose ? 2 : 3, transpose ? column_items : row_items);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int minor[] = {7,0,0,7,19}, sparse_major[] = {0,7,0,7,7}, dense_major[] = {0,7,0,7,0};
    const int minor_size[] = {10,5,5,10,20}, sparse_major_size[] = {4,10,4,10,10}, dense_major_size[] = {4,10,4,10,4};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int m = minor[j], M = dense ? dense_major[j] : sparse_major[j];
            int ms = minor_size[j], Ms = dense ? dense_major_size[j] : sparse_major_size[j];
            int x = transpose ? M : m, y = transpose ? m : M;
            int w = transpose ? Ms : ms, h = transpose ? ms : Ms;
            if (box->x != x*z || box->y != y*z || box->w != w*z || box->h != h*z)
                fprintf(stderr,"leading partial %s t%d dense%d z%d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        ids[j],transpose,dense,z,box->x,box->y,box->w,box->h,x*z,y*z,w*z,h*z);
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
        assert(fill(view,"g")->w == (transpose ? 30 : 39)*z && fill(view,"g")->h == (transpose ? 39 : 30)*z);
    }
    sb_view_destroy(view);
}

/* Discover leading tracks before extending for an auto span: the leading
 * track itself can supply the extra breadth the span needs. */
static void leading_auto_span(int transpose, int dense) {
    const char *row_items = "<div id=a style='grid-column:span 3'></div>"
        "<div id=b style='grid-column:-4;grid-row:1'></div><div id=c></div>";
    const char *column_items = "<div id=a style='grid-row:span 3'></div>"
        "<div id=b style='grid-row:-4;grid-column:1'></div><div id=c></div>";
    char html[1200];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-columns:10px 10px;grid-template-rows:10px 10px;"
        "grid-auto-columns:10px;grid-auto-rows:10px;background:red}#g>div{background:blue}</style>"
        "<div id=g>%s</div>",
        transpose ? (dense ? "column dense" : "column") : (dense ? "row dense" : "row"),
        transpose ? column_items : row_items);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        assert(fill(view,"a")->x == (transpose ? 10 : 0)*z && fill(view,"a")->y == (transpose ? 0 : 10)*z);
        assert(fill(view,"a")->w == (transpose ? 10 : 30)*z && fill(view,"a")->h == (transpose ? 30 : 10)*z);
        assert(fill(view,"b")->x == 0 && fill(view,"b")->y == 0);
        assert(fill(view,"c")->x == (transpose ? (dense ? 0 : 20) : (dense ? 10 : 0))*z);
        assert(fill(view,"c")->y == (transpose ? (dense ? 10 : 0) : (dense ? 0 : 20))*z);
        assert(fill(view,"g")->w == (transpose ? (dense ? 20 : 30) : 30)*z &&
               fill(view,"g")->h == (transpose ? 30 : (dense ? 20 : 30))*z);
    }
    sb_view_destroy(view);
}

static void leading_boundary(int transpose, int major) {
    char html[1000], declaration[96];
    snprintf(declaration, sizeof declaration, transpose ?
             (major ? "grid-column:-257;grid-row:1" : "grid-row:-9;grid-column:1") :
             (major ? "grid-row:-257;grid-column:1" : "grid-column:-9;grid-row:1"));
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-columns:1px 1px;grid-template-rows:1px 1px;grid-auto-columns:1px;"
        "grid-auto-rows:1px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a></div><div id=b style='%s'></div><div id=c></div></div>",
        transpose ? "column" : "row", declaration);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        int mw = major ? 2 : 8, Mh = major ? 256 : 2;
        assert(fill(view,"g")->w == (transpose ? Mh : mw)*z && fill(view,"g")->h == (transpose ? mw : Mh)*z);
        assert(fill(view,"a")->x == (transpose ? 0 : 1)*z && fill(view,"a")->y == (transpose ? 1 : 0)*z);
        assert(fill(view,"b")->x == 0 && fill(view,"b")->y == 0);
        assert(fill(view,"c")->x == (transpose ? (major ? 1 : 0) : (major ? 0 : 2))*z);
        assert(fill(view,"c")->y == (transpose ? (major ? 0 : 2) : (major ? 1 : 0))*z);
    }
    sb_view_destroy(view);
}

static void leading_default_auto(int transpose) {
    const char *row_items = "<div id=a></div><div id=b style='grid-column:-4;grid-row:1;width:7px'></div><div id=c></div>";
    const char *column_items = "<div id=a></div><div id=b style='grid-row:-4;grid-column:1;height:7px'></div><div id=c></div>";
    char html[900];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-columns:10px 10px;grid-template-rows:10px 10px;background:red}"
        "#g>div{background:blue}</style><div id=g>%s</div>", transpose ? "column" : "row",
        transpose ? column_items : row_items);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        if (fill(view,"g")->w != (transpose ? 20 : 27)*z || fill(view,"g")->h != (transpose ? 27 : 20)*z)
            fprintf(stderr,"leading auto t%d z%d: %dx%d expected %dx%d\n",transpose,z,fill(view,"g")->w,fill(view,"g")->h,(transpose ? 20 : 27)*z,(transpose ? 27 : 20)*z);
        assert(fill(view,"g")->w == (transpose ? 20 : 27)*z && fill(view,"g")->h == (transpose ? 27 : 20)*z);
        assert(fill(view,"a")->x == (transpose ? 0 : 7)*z && fill(view,"a")->y == (transpose ? 7 : 0)*z);
        assert(fill(view,"b")->x == 0 && fill(view,"b")->y == 0);
        assert(fill(view,"c")->x == (transpose ? 0 : 17)*z && fill(view,"c")->y == (transpose ? 17 : 0)*z);
    }
    sb_view_destroy(view);
}

/* Chrome: implicit content rows resolve to 48/50.5/45.5px. */
static void automatic_major_content_rows(int dense) {
    char html[1300];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-columns:10px 10px 10px;column-gap:2px;row-gap:4px;background:red}"
        "#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;height:80px'></div>"
        "<div id=b style='grid-row:1;grid-column:2;height:20px'></div>"
        "<div id=c style='height:30px'></div>"
        "<div id=d style='grid-row:span 2;grid-column:2;height:100px'></div>"
        "<div id=e style='height:10px'></div><div id=f style='height:5px'></div></div>",
        dense ? "row dense" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int x[] = {0,12,24,12,24,0}, y1[] = {0,0,0,52,52,107}, y2[] = {0,0,0,104,104,213};
    const int height[] = {80,20,30,100,10,5};
    const char *ids[] = {"a","b","c","d","e","f"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100));
        for (int j = 0; j < 6; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int y = z == 1 ? y1[j] : y2[j];
            if (box->x != x[j]*z || box->y != y || box->w != 10*z || box->h != height[j]*z)
                fprintf(stderr,"auto content %s dense%d z%d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        ids[j],dense,z,box->x,box->y,box->w,box->h,x[j]*z,y,10*z,height[j]*z);
            assert(box->x == x[j]*z && box->y == y && box->w == 10*z && box->h == height[j]*z);
        }
        assert(fill(view,"g")->w == 34*z && fill(view,"g")->h == 152*z);
    }
    sb_view_destroy(view);
}

/* Chrome sparse rows: 43/33/28/28px; dense rows: 48/28/46px. */
static void automatic_content_dense_holes(int dense, int fixed) {
    char html[1100];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-columns:10px 10px 10px;%s column-gap:2px;row-gap:4px;background:red}"
        "#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px'></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div>"
        "<div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", fixed ? "grid-template-rows:20px auto;" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int xs[2][5] = {{24,0,12,12,0}, {24,0,12,0,12}};
    const int ys[2][2][5] = {{{0,47,0,47,84}, {0,0,0,52,52}},
                           {{0,24,0,24,84}, {0,0,0,24,24}}};
    const int heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            assert(box->x == xs[dense][j]*z && box->y == ys[fixed][dense][j]*z &&
                   box->w == 10*z && box->h == heights[j]*z);
        }
        assert(fill(view,"g")->w == 34*z && fill(view,"g")->h == (dense ? 130 : 144)*z);
    }
    sb_view_destroy(view);
}

/* Explicit implicit-row patterns, compared with Chrome in sparse and dense flow. */
static void automatic_content_patterns(int dense, int pattern, int variable) {
    const char *patterns[] = {"auto", "20px auto", "auto 20px"};
    char html[1100];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:%s;"
        "grid-template-columns:10px 10px 10px;--rows:%s;grid-auto-rows:%s;"
        "column-gap:2px;row-gap:4px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px'></div><div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", patterns[pattern], variable ? "var(--rows)" : patterns[pattern]);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int xs[2][5] = {{24,0,12,12,0}, {24,0,12,0,12}};
    const int ys[3][2][5] = {{{0,47,0,47,84}, {0,0,0,52,52}},
                             {{0,24,0,24,84}, {0,0,0,24,24}},
                             {{0,60,0,60,84}, {0,0,0,60,60}}};
    const int total[3][2] = {{144,130}, {144,104}, {144,120}};
    const int heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            if (box->x != xs[dense][j]*z || box->y != ys[pattern][dense][j]*z)
                fprintf(stderr, "pattern %d dense %d z%d %s at %d,%d expected %d,%d\n",
                        pattern,dense,z,ids[j],box->x,box->y,xs[dense][j]*z,ys[pattern][dense][j]*z);
            assert(box->x == xs[dense][j]*z && box->y == ys[pattern][dense][j]*z &&
                   box->w == 10*z && box->h == heights[j]*z);
        }
        assert(fill(view,"g")->w == 34*z && fill(view,"g")->h == total[pattern][dense]*z);
    }
    sb_view_destroy(view);
}

static void automatic_pattern_unit_items(void) {
    const char html[] = "<style>body{margin:0}#g{display:grid;width:max-content;"
        "grid-template-columns:10px 10px 10px;grid-auto-rows:20px auto;"
        "column-gap:2px;row-gap:4px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='height:80px'></div><div id=b style='height:20px'></div>"
        "<div id=c style='height:30px'></div><div id=d style='height:10px'></div>"
        "<div id=e style='height:60px'></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, sizeof html - 1) && !sb_view_layout(view, 320));
    const int x[] = {0,12,24,0,12}, y[] = {0,0,0,24,24}, h[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            assert(box->x == x[j]*z && box->y == y[j]*z && box->w == 10*z && box->h == h[j]*z);
        }
        assert(fill(view,"g")->w == 34*z && fill(view,"g")->h == 84*z);
    }
    sb_view_destroy(view);
}

/* Unsupported span sizing families must remain safe on the fallback path. */
static void automatic_pattern_boundaries(void) {
    const char *styles[] = {"row-gap:5%;", "grid-template-rows:repeat(8,10px);"};
    for (int i = 0; i < 2; ++i) {
        char html[1200];
        int n = snprintf(html, sizeof html,
            "<style>body{margin:0}#g{display:grid;grid-template-columns:10px;"
            "grid-auto-rows:20px auto;%sbackground:red}#g>div{background:blue}</style><div id=g>"
            "<div style='grid-row:span 2;height:80px'></div><div></div><div></div><div></div>"
            "<div></div><div></div><div></div><div></div><div></div><div></div></div>", styles[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = sb_view_create(measure, NULL, NULL);
        assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
        assert(!sb_view_set_zoom(view, 200));
        sb_view_destroy(view);
    }
}

/* A leading implicit track uses the end of the auto-row pattern. */
static void automatic_pattern_leading(void) {
    const char html[] = "<style>body{margin:0}#g{display:grid;width:max-content;"
        "grid-template-columns:10px 10px 10px;grid-template-rows:10px;grid-auto-rows:20px auto;"
        "column-gap:2px;row-gap:4px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:-3 / span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px'></div><div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, sizeof html - 1) && !sb_view_layout(view, 320));
    const int x[] = {24,0,12,12,0}, y[] = {0,0,70,0,70}, h[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            assert(box->x == x[j]*z && box->y == y[j]*z && box->w == 10*z && box->h == h[j]*z);
        }
        assert(fill(view,"g")->w == 34*z && fill(view,"g")->h == 104*z);
    }
    sb_view_destroy(view);
}

static void automatic_content_flex_columns(int dense, int text, int unequal) {
    char html[1400];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;"
        "grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "font-size:10px;line-height:10px;background:red}#g>div{background:blue;min-width:0}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px'>%s</div><div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", unequal ? "1fr 2fr 1fr" : "1fr 1fr 1fr",
        text ? "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    const int widths[2][3] = {{94,154,304},{124,204,404}}, tracks[] = {30,50,100};
    const int xcol[2][5] = {{2,0,1,1,0}, {2,0,1,0,1}};
    const int y[2][5] = {{0,47,0,47,84}, {0,0,0,52,52}};
    const int h[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100) && !sb_view_layout(view, widths[unequal][v] * z));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int col = xcol[dense][j];
            int x = col*(tracks[v]+2) + (unequal && col == 2 ? tracks[v] : 0);
            int w = tracks[v]*(unequal && col == 1 ? 2 : 1);
            assert(box->x == x*z && box->y == y[dense][j]*z && box->w == w*z && box->h == h[j]*z);
        }
        assert(fill(view,"g")->h == (dense ? 130 : 144)*z);
    }
    sb_view_destroy(view);
}

static void automatic_column_patterns(int dense, int pattern, int stretch, int variable) {
    const char *patterns[] = {"auto", "20px auto", "auto 20px"};
    char html[1100];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;width:%s;grid-auto-flow:%s;"
        "grid-template-rows:10px 10px 10px;--tracks:%s;grid-auto-columns:%s;"
        "column-gap:4px;row-gap:2px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-column:span 2;grid-row:3;width:80px'></div>"
        "<div id=b style='width:20px'></div><div id=c style='grid-column:1;grid-row:2;width:30px'></div>"
        "<div id=d style='width:10px'></div><div id=e style='grid-column:span 2;width:60px'></div></div>",
        stretch ? "200px" : "max-content", dense ? "column dense" : "column", patterns[pattern], variable ? "var(--tracks)" : patterns[pattern]);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
    const int ys[2][5] = {{24,0,12,12,0}, {24,0,12,0,12}};
    const int xs[3][2][5] = {{{0,47,0,47,84}, {0,0,0,52,52}},
                             {{0,24,0,24,84}, {0,0,0,24,24}},
                             {{0,60,0,60,84}, {0,0,0,60,60}}};
    const int total[3][2] = {{144,130}, {144,104}, {144,120}};
    const int widths[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int x = stretch && !dense && j == 4 ? 112 : xs[pattern][dense][j];
            if (box->x != x*z || box->y != ys[dense][j]*z)
                fprintf(stderr, "column pattern %d dense %d z%d %s at %d,%d expected %d,%d\n",
                        pattern,dense,z,ids[j],box->x,box->y,x*z,ys[dense][j]*z);
            assert(box->x == x*z && box->y == ys[dense][j]*z &&
                   box->w == widths[j]*z && box->h == 10*z);
        }
        assert(fill(view,"g")->w == (stretch ? 200 : total[pattern][dense])*z && fill(view,"g")->h == 34*z);
    }
    sb_view_destroy(view);
}

static void automatic_column_pattern_leading(void) {
    const char html[] = "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:column;"
        "grid-template-rows:10px 10px 10px;grid-template-columns:10px;grid-auto-columns:20px auto;"
        "column-gap:4px;row-gap:2px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-column:-3 / span 2;grid-row:3;width:80px'></div>"
        "<div id=b style='width:20px'></div><div id=c style='grid-column:1;grid-row:2;width:30px'></div>"
        "<div id=d style='width:10px'></div><div id=e style='grid-column:span 2;width:60px'></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, sizeof html - 1) && !sb_view_layout(view, 320));
    const int y[] = {24,0,12,12,0}, x[] = {0,0,70,0,70}, w[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            assert(box->x == x[j]*z && box->y == y[j]*z && box->w == w[j]*z && box->h == 10*z);
        }
        assert(fill(view,"g")->w == 104*z && fill(view,"g")->h == 34*z);
    }
    sb_view_destroy(view);
}

static void automatic_column_pattern_boundaries(void) {
    const char *styles[] = {"column-gap:5%;", "grid-template-columns:repeat(8,10px);"};
    for (int i = 0; i < 2; ++i) {
        char html[1200];
        int n = snprintf(html, sizeof html,
            "<style>body{margin:0}#g{display:grid;grid-auto-flow:column;grid-template-rows:10px;"
            "grid-auto-columns:20px auto;%sbackground:red}#g>div{background:blue}</style><div id=g>"
            "<div style='grid-column:span 2;width:80px'></div><div></div><div></div><div></div>"
            "<div></div><div></div><div></div><div></div><div></div><div></div></div>", styles[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = sb_view_create(measure, NULL, NULL);
        assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 320));
        assert(!sb_view_set_zoom(view, 200));
        sb_view_destroy(view);
    }
}

static void automatic_column_pattern_units(void) {
    const char html[] = "<style>body{margin:0}#g{display:grid;width:max-content;grid-auto-flow:column;"
        "grid-template-rows:10px 10px 10px;grid-auto-columns:20px auto;column-gap:4px;row-gap:2px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='width:80px'></div><div id=b style='width:20px'></div>"
        "<div id=c style='width:30px'></div><div id=d style='width:10px'></div>"
        "<div id=e style='width:60px'></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, sizeof html - 1) && !sb_view_layout(view, 320));
    const int y[] = {0,12,24,0,12}, x[] = {0,0,0,24,24}, w[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            assert(box->x == x[j]*z && box->y == y[j]*z && box->w == w[j]*z && box->h == 10*z);
        }
        assert(fill(view,"g")->w == 84*z && fill(view,"g")->h == 34*z);
    }
    sb_view_destroy(view);
}

/* Chrome freezes the first flexible column at the 200px text floor. */
static void automatic_content_flex_floor(int dense, int mode, int text_span) {
    char html[1400];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;"
        "grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;%s%s'>WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", mode == 4 ? "minmax(80px,1fr) 1fr 1fr" :
        mode == 5 ? "minmax(0,1fr) 1fr 1fr" : "1fr 1fr 1fr",
        mode == 1 ? "min-width:0" : mode == 2 ? "overflow:hidden" :
        mode == 3 ? "overflow:clip" : "", text_span ? ";grid-row:span 2" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    const int widths[] = {214,304,604}, release[] = {70,100,200}, others[] = {5,50,200};
    const int cols[2][2][5] = {{{2,0,1,1,0}, {2,0,1,0,1}},
                               {{2,0,1,1,1}, {2,0,1,1,0}}};
    const int ys[2][2][5] = {{{0,47,0,47,84}, {0,0,0,52,52}},
                             {{0,52,0,52,84}, {0,0,0,52,84}}};
    const int heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100) && !sb_view_layout(view, widths[v] * z));
        int first = mode == 4 ? (v == 0 ? 80 : release[v]) :
                    mode == 1 || mode == 2 || mode == 5 ? release[v] : 200;
        int other = mode == 4 ? (v == 0 ? 65 : release[v]) :
                    mode == 1 || mode == 2 || mode == 5 ? release[v] : others[v];
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int col = cols[text_span][dense][j];
            int x = col == 0 ? 0 : first + 2 + (col == 2 ? other + 2 : 0);
            int w = col == 0 ? first : other;
            if (box->x != x*z || box->y != ys[text_span][dense][j]*z || box->w != w*z)
                fprintf(stderr, "floor dense%d mode%d v%d z%d %s %d,%d %d expected %d,%d %d\n",
                        dense,mode,v,z,ids[j],box->x,box->y,box->w,x*z,ys[text_span][dense][j]*z,w*z);
            assert(box->x == x*z && box->y == ys[text_span][dense][j]*z && box->w == w*z && box->h == heights[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void automatic_content_flex_floor_leading(void) {
    const char html[] = "<style>body{margin:0}#g{display:grid;grid-template-columns:1fr 1fr 1fr;"
        "grid-auto-columns:10px;column-gap:2px;row-gap:4px;font-size:10px;line-height:10px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=lead style='grid-column:-5;grid-row:1;height:10px'></div>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;grid-column:1'>WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>";
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, sizeof html - 1));
    const int x[] = {0,220,12,214,214,0}, y[] = {0,0,47,0,47,84};
    const int w[] = {10,4,200,4,4,10}, h[] = {10,80,20,30,10,60};
    const char *ids[] = {"lead","a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100) && !sb_view_layout(view, 224 * z));
        for (int j = 0; j < 6; ++j) {
            const sb_command *box = fill(view, ids[j]);
            assert(box->x == x[j]*z && box->y == y[j]*z && box->w == w[j]*z && box->h == h[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void automatic_content_subunit(int dense, int released, int alignment, int full, int content_min) {
    char html[1300];
    const char *alignments[] = {"start", "end", "space-between"};
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;justify-content:%s;"
        "grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;%s'>WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", alignments[alignment],
        content_min ? (full ? "minmax(min-content,.5fr) 1fr 1fr" :
                              "minmax(min-content,.25fr) .25fr .25fr") :
                      (full ? ".5fr 1fr 1fr" : ".25fr .25fr .25fr"),
        released ? "overflow:hidden" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    const int widths[] = {304,604,1004}, floor_first[] = {200,200,250}, floor_other[] = {25,100,250};
    const int free_track[] = {75,150,250}, floor_spare[] = {50,200,250}, free_spare[] = {75,150,250};
    const int cols[2][5] = {{2,0,1,1,0}, {2,0,1,0,1}};
    const int ys[2][5] = {{0,47,0,47,84}, {0,0,0,52,52}};
    const int heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100) && !sb_view_layout(view, widths[v] * z));
        const int full_first[2][3] = {{200,200,200}, {60,120,200}};
        const int full_other[2][3] = {{50,200,400}, {120,240,400}};
        int effective_release = released && !content_min;
        int first = full ? full_first[effective_release][v] : effective_release ? free_track[v] : floor_first[v];
        int other = full ? full_other[effective_release][v] : effective_release ? free_track[v] : floor_other[v];
        int spare = full ? 0 : effective_release ? free_spare[v] : floor_spare[v];
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int col = cols[dense][j], offset = alignment == 1 ? spare : 0;
            int x = offset + (col ? first + 2 : 0) + (col == 2 ? other + 2 : 0);
            if (alignment == 2) x += col * (spare / 2);
            int w = col == 0 ? first : other;
            if (box->x != x*z || box->y != ys[dense][j]*z || box->w != w*z)
                fprintf(stderr, "subunit dense%d release%d align%d v%d z%d %s %d,%d %d expected %d,%d %d\n",
                        dense,released,alignment,v,z,ids[j],box->x,box->y,box->w,x*z,ys[dense][j]*z,w*z);
            assert(box->x == x*z && box->y == ys[dense][j]*z && box->w == w*z && box->h == heights[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void automatic_content_subunit_rounding(void) {
    const char html[] = "<style>body{margin:0}#g{display:grid;grid-template-columns:.25fr .25fr .25fr;"
        "column-gap:3px;row-gap:4px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px'></div><div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, sizeof html - 1));
    const int x[2][3] = {{0,77,155},{0,155,309}}, w[2][3] = {{74,75,74},{149,148,149}};
    const int col[] = {2,0,1,1,0}, y[] = {0,47,0,47,84}, h[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100) && !sb_view_layout(view, 303 * z));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            if (box->x != x[z-1][col[j]] || box->w != w[z-1][col[j]])
                fprintf(stderr,"round z%d %s x%d w%d expected x%d w%d\n",z,ids[j],
                        box->x,box->w,x[z-1][col[j]],w[z-1][col[j]]);
            assert(box->x == x[z-1][col[j]] && box->w == w[z-1][col[j]] &&
                   box->y == y[j]*z && box->h == h[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void subunit_column_span(void) {
    const char html[] = "<style>body{margin:0}#g{display:grid;justify-content:end;"
        "grid-template-columns:.25fr .25fr .25fr;grid-auto-rows:10px;column-gap:2px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a></div><div id=b style='grid-column:span 2'></div><div id=c></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, sizeof html - 1));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100) && !sb_view_layout(view, 304 * z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        assert(a->x == 75*z && a->w == 75*z && b->x == 152*z && b->w == 152*z &&
               c->x == 75*z && c->y == 10*z && c->w == 75*z);
    }
    sb_view_destroy(view);
}

static void fractional_flex_minimum(int dense, int percent, int subunit) {
    char html[1300];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;"
        "grid-template-columns:minmax(%s,%s) %s %s;column-gap:2px;row-gap:4px;"
        "font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px'>WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", percent ? "40%" : "80.5px",
        subunit ? ".25fr" : "1fr", subunit ? ".25fr" : "1fr", subunit ? ".25fr" : "1fr");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    const int widths[] = {214,304};
    const int left[2][2][2][3] = {{{{0,83,149},{0,165,299}}, {{0,102,204},{0,204,408}}},
                                  {{{0,88,152},{0,175,304}}, {{0,124,215},{0,247,430}}}};
    const int right[2][2][2][3] = {{{{81,147,214},{161,295,428}}, {{100,202,304},{200,404,608}}},
                                   {{{86,150,214},{171,300,428}}, {{122,213,304},{243,426,608}}}};
    const int sub_left[2][2][2][3] = {{{{0,83,117},{0,165,234}}, {{0,83,139},{0,165,279}}},
                                      {{{0,88,121},{0,175,241}}, {{0,124,170},{0,247,340}}}};
    const int sub_right[2][2][2][3] = {{{{81,115,149},{161,230,299}}, {{81,137,194},{161,275,389}}},
                                       {{{86,119,152},{171,237,304}}, {{122,168,215},{243,336,430}}}};
    const int cols[2][5] = {{2,0,1,1,0},{2,0,1,0,1}};
    const int ys[2][5] = {{0,47,0,47,84},{0,0,0,52,52}}, heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 2; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100) && !sb_view_layout(view,widths[v]*z));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int col = cols[dense][j];
            int l = subunit ? sub_left[percent][v][z-1][col] : left[percent][v][z-1][col];
            int r = subunit ? sub_right[percent][v][z-1][col] : right[percent][v][z-1][col];
            if (box->x != l || box->w != r-l)
                fprintf(stderr,"min percent%d dense%d v%d z%d %s x%d w%d expected x%d w%d\n",
                        percent,dense,v,z,ids[j],box->x,box->w,l,r-l);
            assert(box->x == l && box->w == r-l && box->y == ys[dense][j]*z && box->h == heights[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void percent_flex_minimum_gap(void) {
    const char html[] = "<style>body{margin:0}#g{display:grid;grid-template-columns:minmax(40%,1fr) 1fr 1fr;"
        "column-gap:5%;row-gap:4px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px'></div><div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, sizeof html - 1));
    const int left[2][3] = {{0,96,160},{0,193,321}}, right[2][3] = {{86,150,214},{171,300,428}};
    const int cols[] = {2,0,1,1,0}, ys[] = {0,47,0,47,84}, heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100) && !sb_view_layout(view,214*z));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int col = cols[j], l = left[z-1][col], r = right[z-1][col];
            if (box->x != l || box->w != r-l)
                fprintf(stderr,"percent gap z%d %s x%d w%d expected x%d w%d\n",z,ids[j],box->x,box->w,l,r-l);
            assert(box->x == l && box->w == r-l && box->y == ys[j]*z && box->h == heights[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void mixed_flex_min_content(int dense, int mode, int text_span, int text_case) {
    char html[1400];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;"
        "grid-template-columns:minmax(min-content,1fr) 1fr 1fr;column-gap:2px;row-gap:4px;"
        "font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;%s%s'>%s</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", mode == 1 ? "min-width:0" : mode == 2 ? "overflow:hidden" :
        mode == 3 ? "overflow:clip" : "", text_span ? ";grid-row:span 2" : "",
        text_case == 0 ? "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" :
        text_case == 1 ? "WWWWWWWWWWWWWWWWWWWW<span>WWWWWWWWWWWWWWWWWWWW</span>" :
                         "WWWWWWWWWW <span>WWWWWWWWWWWWWWWWWWWW</span>");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    const int widths[] = {214,304,604}, others[] = {5,50,200}, wrap_others[] = {55,100,200};
    const int cols[2][2][5] = {{{2,0,1,1,0}, {2,0,1,0,1}},
                               {{2,0,1,1,1}, {2,0,1,1,0}}};
    const int ys[2][2][5] = {{{0,47,0,47,84}, {0,0,0,52,52}},
                             {{0,52,0,52,84}, {0,0,0,52,84}}};
    const int heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100) && !sb_view_layout(view,widths[v]*z));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int col = cols[text_span][dense][j], other = text_case == 2 ? wrap_others[v] : others[v];
            int first = text_case == 2 && v < 2 ? 100 : 200;
            int x = col == 0 ? 0 : first + 2 + (col == 2 ? other + 2 : 0);
            int w = col == 0 ? first : other;
            if (box->x != x*z || box->w != w*z || box->y != ys[text_span][dense][j]*z)
                fprintf(stderr,"min-content dense%d mode%d span%d v%d z%d %s %d,%d %d expected %d,%d %d\n",
                        dense,mode,text_span,v,z,ids[j],box->x,box->y,box->w,x*z,ys[text_span][dense][j]*z,w*z);
            assert(box->x == x*z && box->w == w*z && box->y == ys[text_span][dense][j]*z && box->h == heights[j]*z);
        }
    }
    sb_view_destroy(view);
}

/* These unsupported items retain the existing fallback and must stay safe. */
static void mixed_min_content_boundaries(void) {
    const char *items[] = {
        "<div style='height:20px;width:50%'>WWWW</div>",
        "<div style='height:20px;max-width:20%'>WWWW</div>",
        "<div style='height:20px;min-width:30%'>WWWW</div>",
        "<div style='height:20px'><span style='font-size:20px'>WWWW</span></div>",
        "<div style='height:20px;grid-column:span 2'>WWWW</div>",
        "<div style='height:20px;grid-column:span 2;min-width:0'>WWWW</div>",
        "<div style='height:20px;grid-column:span 2;overflow:hidden'>WWWW</div>",
        "<div style='height:20px;grid-column:span 2;overflow:hidden;min-width:120px'></div>",
        "<div style='width:50%;position:relative'>WWWW</div>",
        "<div style='height:50%;width:50%;margin-left:auto;position:relative'>WWWW</div>",
        "<div style='height:20px;width:120px;grid-column:span 2'>WWWW</div>",
        "<div style='height:20px;max-width:10ch'>WWWW</div>",
        "<div style='height:20px;width:24.14ch'>WWWW</div>",
        "<div style='height:20px;padding-left:10%'>WWWW</div>",
        "<div style='height:20px;padding-top:10%'>WWWW</div>",
        "<div style='padding:5%;position:relative'>WWWW</div>",
        "<div style='height:20px;border:2px solid;grid-column:span 2;overflow:hidden'></div>",
        "<div style='height:20px;margin-left:10%'>WWWW</div>",
        "<div style='height:20px;margin-right:0%'>WWWW</div>",
        "<div style='height:20px;margin-left:auto;grid-column:span 2'>WWWW</div>",
        "<div style='height:20px;margin-left:12px;grid-column:span 2;min-width:0'></div>",
        "<div style='margin-left:-12px;position:relative'><span style='position:relative'>WWWW</span></div>",
        "<div style='width:120px;position:relative'><span style='position:absolute'>WWWW</span></div>",
        "<div style='width:120px;position:relative'><span style='z-index:1'>WWWW</span></div>"
    };
    for (int i = 0; i < 24; ++i) {
        char html[1200];
        int n = snprintf(html, sizeof html,
            "<style>body{margin:0}#g{display:grid;grid-template-columns:minmax(min-content,1fr) 1fr 1fr;"
            "column-gap:2px;row-gap:4px;background:red}#g>div{background:blue}</style><div id=g>"
            "<div style='grid-row:span 2;grid-column:3;height:80px'></div>%s"
            "<div style='grid-row:1;grid-column:2;height:30px'></div><div style='height:10px'></div></div>", items[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = sb_view_create(measure, NULL, NULL);
        assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view,214));
        assert(!sb_view_set_zoom(view,200));
        sb_view_destroy(view);
    }
}

static void mixed_flex_item_limits(int dense, int content, int mode, int text_span) {
    const char *rules[] = {"min-width:120px", "max-width:80px", "min-width:120px;max-width:80px",
                           "min-width:120px;overflow:hidden"};
    char html[1500];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;grid-template-columns:%s;"
        "column-gap:2px;row-gap:4px;font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style>"
        "<div id=g><div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;%s%s'>WWWWWWWWWWWWWWWWWWWW<span>WWWWWWWWWWWWWWWWWWWW</span></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr", rules[mode],
        text_span ? ";grid-row:span 2" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    const int widths[] = {214,304,604};
    const int first120[] = {120,120,200}, other120[] = {45,90,200};
    const int first80[] = {80,100,200}, other80[] = {65,100,200};
    const int first200[] = {200,200,200}, other200[] = {5,50,200};
    const int cols[2][2][5] = {{{2,0,1,1,0}, {2,0,1,0,1}}, {{2,0,1,1,1}, {2,0,1,1,0}}};
    const int ys[2][2][5] = {{{0,47,0,47,84}, {0,0,0,52,52}}, {{0,52,0,52,84}, {0,0,0,52,84}}};
    const int heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z * 100) && !sb_view_layout(view,widths[v]*z));
        int first = mode == 1 ? first80[v] : content && (mode == 0 || mode == 3) ? first200[v] : first120[v];
        int other = mode == 1 ? other80[v] : content && (mode == 0 || mode == 3) ? other200[v] : other120[v];
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view, ids[j]);
            int col = cols[text_span][dense][j], x = col ? first + 2 + (col == 2 ? other + 2 : 0) : 0;
            int w = col ? other : first;
            if (j == 1 && mode == 1) w = 80;
            if (j == 1 && mode == 2) w = 120;
            if (box->x != x*z || box->y != ys[text_span][dense][j]*z || box->w != w*z)
                fprintf(stderr,"item limits dense%d content%d mode%d v%d z%d %s %d,%d %d expected %d,%d %d\n",
                        dense,content,mode,v,z,ids[j],box->x,box->y,box->w,x*z,ys[text_span][dense][j]*z,w*z);
            assert(box->x == x*z && box->y == ys[text_span][dense][j]*z && box->w == w*z && box->h == heights[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void mixed_flex_empty_minimum(int content) {
    char html[1100];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;min-width:120px'></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,214*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        assert(a->x == 169*z && a->w == 45*z && b->x == 0 && b->w == 120*z &&
               c->x == 122*z && c->w == 45*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_fixed_item(int dense, int content, int mode, int align, int span, int empty) {
    const char *rules[] = {"", "min-width:0", "overflow:hidden", "max-width:80px", "min-width:140px;max-width:80px"};
    const char *alignments[] = {"start", "center", "end"};
    char html[1500];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;grid-template-columns:%s;"
        "column-gap:2px;row-gap:4px;font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style>"
        "<div id=g><div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;width:120px;justify-self:%s;%s%s'>"
        "%s</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr",
        alignments[align], rules[mode], span ? ";grid-row:span 2" : "",
        empty ? "" : "WWWWWWWWWWWWWWWWWWWW<span>WWWWWWWWWWWWWWWWWWWW</span>");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n));
    const int widths[] = {214,304,604};
    const int first120[] = {120,120,200}, other120[] = {45,90,200};
    const int first80[] = {80,100,200}, other80[] = {65,100,200};
    const int first140[] = {140,140,200}, other140[] = {35,80,200};
    const int cols[2][2][5] = {{{2,0,1,1,0}, {2,0,1,0,1}}, {{2,0,1,1,1}, {2,0,1,1,0}}};
    const int ys[2][2][5] = {{{0,47,0,47,84}, {0,0,0,52,52}}, {{0,52,0,52,84}, {0,0,0,52,84}}};
    const int heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,widths[v]*z));
        int first = mode == 3 ? first80[v] : mode == 4 ? first140[v] : first120[v];
        int other = mode == 3 ? other80[v] : mode == 4 ? other140[v] : other120[v];
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view,ids[j]);
            int col = cols[span][dense][j], x = col ? first+2+(col==2 ? other+2 : 0) : 0;
            int w = col ? other : first;
            if (j == 1) {
                w = mode == 3 ? 80 : mode == 4 ? 140 : 120;
                x += align == 1 ? (first-w)/2 : align == 2 ? first-w : 0;
            }
            if (box->x != x*z || box->y != ys[span][dense][j]*z || box->w != w*z)
                fprintf(stderr,"fixed dense%d content%d mode%d align%d span%d v%d z%d %s %d,%d %d expected %d,%d %d\n",
                        dense,content,mode,align,span,v,z,ids[j],box->x,box->y,box->w,x*z,ys[span][dense][j]*z,w*z);
            assert(box->x == x*z && box->y == ys[span][dense][j]*z && box->w == w*z && box->h == heights[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void mixed_flex_fixed_subunit(int content) {
    char html[1100];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;width:120px'></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        content ? "minmax(min-content,.25fr) .25fr .25fr" : ".25fr .25fr .25fr");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,304*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        assert(a->x == 169*z && a->w == 45*z && b->x == 0 && b->w == 120*z &&
               c->x == 122*z && c->w == 45*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_zero_item(int content, int minimum) {
    char html[1100];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;width:0;%s'>WWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr", minimum ? "min-width:120px" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,214*z));
        const sb_command *a = fill(view,"a"), *c = fill(view,"c");
        assert(a->x == (minimum ? 169 : 144)*z && a->w == (minimum ? 45 : 70)*z &&
               c->x == (minimum ? 122 : 72)*z && c->w == (minimum ? 45 : 70)*z);
        if (minimum) assert(fill(view,"b")->w == 120*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_edges(int dense, int content, int mode, int align, int span) {
    const char *rules[] = {"", "min-width:120px", "max-width:80px", "width:120px",
                           "width:120px;box-sizing:border-box", "min-width:0", "overflow:hidden",
                           "box-sizing:border-box;min-width:120px", "box-sizing:border-box;max-width:80px"};
    const char *alignments[] = {"stretch", "center", "end"};
    char html[1500];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;grid-template-columns:%s;"
        "column-gap:2px;row-gap:4px;font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style>"
        "<div id=g><div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;padding-left:7px;padding-right:3px;border:2px solid;justify-self:%s;%s%s'>"
        "WWWWWWWWWWWWWWWWWWWW<span>WWWWWWWWWWWWWWWWWWWW</span></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr",
        alignments[align], rules[mode], span ? ";grid-row:span 2" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    const int widths[] = {244,304,604};
    const int first214[] = {214,214,214}, other214[] = {13,43,193};
    const int first134[] = {134,134,200}, other134[] = {53,83,200};
    const int first94[] = {94,100,200}, other94[] = {73,100,200};
    const int first120[] = {120,120,200}, other120[] = {60,90,200};
    const int equal[] = {80,100,200};
    const int cols[2][2][5] = {{{2,0,1,1,0},{2,0,1,0,1}}, {{2,0,1,1,1},{2,0,1,1,0}}};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,widths[v]*z));
        int group = mode == 0 || (content && (mode == 1 || mode == 5 || mode == 6 || mode == 7)) ? 0 :
                    mode == 1 || mode == 3 ? 1 : mode == 2 ? 2 : mode == 4 || mode == 7 ? 3 : 4;
        int first = group == 0 ? first214[v] : group == 1 ? first134[v] : group == 2 ? first94[v] :
                    group == 3 ? first120[v] : equal[v];
        int other = group == 0 ? other214[v] : group == 1 ? other134[v] : group == 2 ? other94[v] :
                    group == 3 ? other120[v] : equal[v];
        const int ys[2][2][5] = {{{0, (mode == 4 || mode >= 7) ? 47 : 45,0, (mode == 4 || mode >= 7) ? 47 : 45,84}, {0,0,0,52,52}},
                                  {{0,52,0,52,84}, {0,0,0,52,84}}};
        const int heights[] = {80, (mode == 4 || mode >= 7) ? 20 : 24,30,10,60};
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view,ids[j]);
            int col = cols[span][dense][j], x = col ? first+2+(col==2 ? other+2 : 0) : 0;
            int w = col ? other : first;
            if (j == 1) {
                if (mode == 2 && w > 94) w = 94;
                if (mode == 8 && w > 80) w = 80;
                if (mode == 3) w = 134;
                if (mode == 4) w = 120;
                x += align == 1 ? (first-w)/2 : align == 2 ? first-w : 0;
            }
            if (box->x != x*z || box->y != ys[span][dense][j]*z || box->w != w*z || box->h != heights[j]*z)
                fprintf(stderr,"edges dense%d content%d mode%d align%d v%d z%d %s %d,%d %dx%d expected %d,%d %dx%d\n",
                        dense,content,mode,align,v,z,ids[j],box->x,box->y,box->w,box->h,x*z,ys[span][dense][j]*z,w*z,heights[j]*z);
            assert(box->x == x*z && box->y == ys[span][dense][j]*z && box->w == w*z && box->h == heights[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void mixed_flex_edge_control(int border) {
    char html[1100];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:1fr 1fr 1fr;column-gap:2px;row-gap:4px;"
        "font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;%s'>WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        border ? "border:2px solid" : "padding-left:7px;padding-right:3px");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,244*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        assert(a->x == (border ? 226 : 229)*z && a->w == (border ? 18 : 15)*z &&
               b->w == (border ? 204 : 210)*z && b->y == (border ? 45 : 47)*z &&
               b->h == (border ? 24 : 20)*z && c->x == (border ? 206 : 212)*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_edges_subunit(int content) {
    char html[1100];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;padding-left:7px;padding-right:3px;border:2px solid'>"
        "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        content ? "minmax(min-content,.25fr) .25fr .25fr" : ".25fr .25fr .25fr");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,318*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        assert(a->x == 243*z && a->w == 25*z && b->w == 214*z && b->y == 45*z && b->h == 24*z &&
               c->x == 216*z && c->w == 25*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_empty_edges(int content) {
    char html[1100];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;padding-left:7px;padding-right:3px;border:2px solid'></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,34*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        assert(a->x == 26*z && a->w == 8*z && b->w == 14*z && b->y == 45*z && b->h == 24*z &&
               c->x == 16*z && c->w == 8*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_margins(int dense, int content, int mode, int align, int span) {
    const char *rules[] = {"", "min-width:120px", "max-width:80px", "width:120px", "min-width:0", "overflow:hidden"};
    const char *alignments[] = {"stretch", "center", "end"};
    char html[1500];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;grid-template-columns:%s;"
        "column-gap:2px;row-gap:4px;font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style>"
        "<div id=g><div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;margin-left:8px;margin-right:4px;justify-self:%s;%s%s'>"
        "WWWWWWWWWWWWWWWWWWWW<span>WWWWWWWWWWWWWWWWWWWW</span></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr",
        alignments[align], rules[mode], span ? ";grid-row:span 2" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    const int widths[] = {244,304,604};
    const int first212[] = {212,212,212}, other212[] = {14,44,194};
    const int first132[] = {132,132,200}, other132[] = {54,84,200};
    const int first92[] = {92,100,200}, other92[] = {74,100,200}, equal[] = {80,100,200};
    const int cols[2][2][5] = {{{2,0,1,1,0},{2,0,1,0,1}},{{2,0,1,1,1},{2,0,1,1,0}}};
    const int ys[2][2][5] = {{{0,47,0,47,84},{0,0,0,52,52}},{{0,52,0,52,84},{0,0,0,52,84}}};
    const int heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,widths[v]*z));
        int group = mode == 0 || (content && (mode == 1 || mode == 4 || mode == 5)) ? 0 :
                    mode == 1 || mode == 3 ? 1 : mode == 2 ? 2 : 3;
        int first = group == 0 ? first212[v] : group == 1 ? first132[v] : group == 2 ? first92[v] : equal[v];
        int other = group == 0 ? other212[v] : group == 1 ? other132[v] : group == 2 ? other92[v] : equal[v];
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view,ids[j]);
            int col = cols[span][dense][j], x = col ? first+2+(col==2 ? other+2 : 0) : 0;
            int w = col ? other : first;
            if (j == 1) {
                w -= 12;
                if (mode == 2 && w > 80) w = 80;
                if (mode == 3) w = 120;
                x += 8 + (align == 1 ? (first-12-w)/2 : align == 2 ? first-12-w : 0);
            }
            if (box->x != x*z || box->y != ys[span][dense][j]*z || box->w != w*z)
                fprintf(stderr,"margins dense%d content%d mode%d align%d span%d v%d z%d %s %d,%d %d expected %d,%d %d\n",
                        dense,content,mode,align,span,v,z,ids[j],box->x,box->y,box->w,x*z,ys[span][dense][j]*z,w*z);
            assert(box->x == x*z && box->y == ys[span][dense][j]*z && box->w == w*z && box->h == heights[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void mixed_flex_margin_edges(int content, int mode) {
    const char *rules[] = {"", "width:120px", "width:120px;box-sizing:border-box"};
    char html[1400];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;margin-left:8px;margin-right:4px;"
        "padding-left:7px;padding-right:3px;border:2px solid;%s'>"
        "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr", rules[mode]);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    const int first[] = {226,146,132}, other[] = {7,47,54}, item[] = {214,134,120};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,244*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c"), *e = fill(view,"e");
        assert(a->x == (first[mode]+other[mode]+4)*z && a->w == other[mode]*z &&
               b->x == 8*z && b->w == item[mode]*z && b->y == (mode == 2 ? 47 : 45)*z &&
               c->x == (first[mode]+2)*z && c->w == other[mode]*z && e->w == first[mode]*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_negative_margins(int content, int mode, int large) {
    const char *rules[] = {"", "min-width:0", "overflow:hidden", "width:120px"};
    char html[1300];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;%s;%s'>"
        "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr",
        large ? "margin-left:-150px;margin-right:-100px" : "margin-left:-8px;margin-right:-4px", rules[mode]);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,244*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        int released = large || (!content && mode && mode != 3);
        int first = released ? 80 : mode == 3 ? 108 : 188;
        int other = released ? 80 : mode == 3 ? 66 : 26;
        int left = large ? -150 : -8, margins = large ? 250 : 12;
        int item_width = mode == 3 ? 120 : first + margins;
        if (a->x != (first+other+4)*z || a->w != other*z || b->x != left*z || b->w != item_width*z)
            fprintf(stderr,"negative content%d mode%d z%d a %d/%d b %d/%d\n",content,mode,z,a->x,a->w,b->x,b->w);
        assert(a->x == (first+other+4)*z && a->w == other*z && b->x == left*z && b->w == item_width*z &&
               c->x == (first+2)*z && c->w == other*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_margins_subunit(int content) {
    char html[1100];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;margin-left:8px;margin-right:4px'>"
        "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        content ? "minmax(min-content,.25fr) .25fr .25fr" : ".25fr .25fr .25fr");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,316*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        assert(a->x == 241*z && a->w == 25*z && b->x == 8*z && b->w == 200*z &&
               c->x == 214*z && c->w == 25*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_negative_alignment(int align) {
    char html[1100];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:1fr 1fr 1fr;column-gap:2px;row-gap:4px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;width:120px;margin-left:-8px;margin-right:-4px;justify-self:%s'></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        align ? "end" : "center");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,604*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b");
        assert(a->x == 404*z && a->w == 200*z && b->x == (align ? 84 : 38)*z && b->w == 120*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_auto_margins(int dense, int content, int mode, int span) {
    const char *rules[] = {"width:120px;margin-left:auto", "width:120px;margin-right:auto",
                           "width:120px;margin-left:auto;margin-right:auto;justify-self:end",
                           "margin-left:auto;margin-right:auto;justify-self:start"};
    char html[1500];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;grid-template-columns:%s;"
        "column-gap:2px;row-gap:4px;font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style>"
        "<div id=g><div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;%s%s'>WWWWWWWWWWWWWWWWWWWW<span>WWWWWWWWWWWWWWWWWWWW</span></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr",
        rules[mode], span ? ";grid-row:span 2" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    const int widths[] = {214,304,604,904}, first120[] = {120,120,200,300}, other120[] = {45,90,200,300};
    const int first200[] = {200,200,200,300}, other200[] = {5,50,200,300};
    const int cols[2][2][5] = {{{2,0,1,1,0},{2,0,1,0,1}},{{2,0,1,1,1},{2,0,1,1,0}}};
    const int ys[2][2][5] = {{{0,47,0,47,84},{0,0,0,52,52}},{{0,52,0,52,84},{0,0,0,52,84}}};
    const int heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 4; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,widths[v]*z));
        int first = mode == 3 ? first200[v] : first120[v], other = mode == 3 ? other200[v] : other120[v];
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view,ids[j]);
            int col = cols[span][dense][j], x = col ? first+2+(col==2 ? other+2 : 0) : 0;
            int w = col ? other : first;
            if (j == 1) {
                w = mode == 3 ? 200 : 120;
                x += mode == 0 ? first-w : mode >= 2 ? (first-w)/2 : 0;
            }
            if (box->x != x*z || box->y != ys[span][dense][j]*z || box->w != w*z)
                fprintf(stderr,"auto margins dense%d content%d mode%d span%d v%d z%d %s %d,%d %d expected %d,%d %d\n",
                        dense,content,mode,span,v,z,ids[j],box->x,box->y,box->w,x*z,ys[span][dense][j]*z,w*z);
            assert(box->x == x*z && box->y == ys[span][dense][j]*z && box->w == w*z && box->h == heights[j]*z);
        }
    }
    if (mode == 2) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,607*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b");
        assert(a->x == 406*z && a->w == 201*z && b->x == (z == 1 ? 41 : 81) && b->w == 120*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_auto_margin_edges(int content, int mode) {
    char html[1300];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-template-columns:%s;column-gap:2px;row-gap:4px;"
        "font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;%s'>WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr",
        mode == 1 ? "width:120px;margin-left:auto;margin-right:-4px" :
        mode == 2 ? "margin-left:auto;margin-right:auto;padding-left:7px;padding-right:3px;border:2px solid" :
                    "width:120px;margin-left:auto;margin-right:4px;padding-left:7px;padding-right:3px;border:2px solid");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,(mode == 2 ? 904 : 604)*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        assert(a->x == (mode == 2 ? 604 : 404)*z && a->w == (mode == 2 ? 300 : 200)*z &&
               b->x == (mode == 1 ? 84 : mode == 2 ? 43 : 62)*z &&
               b->w == (mode == 1 ? 120 : mode == 2 ? 214 : 134)*z &&
               b->y == (mode == 1 ? 47 : 45)*z && b->h == (mode == 1 ? 20 : 24)*z &&
               c->x == (mode == 2 ? 302 : 202)*z);
    }
    sb_view_destroy(view);
}

static void mixed_relative_item(int dense, int content, int offsets, int span, int auto_margin) {
    const char *rules[] = {"left:10px;top:7px", "right:10px;bottom:7px", "left:10%;top:20%",
                           "left:10px;right:50px;top:7px;bottom:50px"};
    char html[1500];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;grid-template-columns:%s;"
        "column-gap:2px;row-gap:4px;font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style>"
        "<div id=g><div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='position:relative;width:120px;height:20px;%s%s%s'>"
        "WWWWWWWWWWWWWWWWWWWW<span>WWWWWWWWWWWWWWWWWWWW</span></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr",
        rules[offsets], span ? ";grid-row:span 2" : "", auto_margin ? ";margin-left:auto" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    const int widths[] = {214,304,604}, first[] = {120,120,200}, other[] = {45,90,200};
    const int cols[2][2][5] = {{{2,0,1,1,0},{2,0,1,0,1}},{{2,0,1,1,1},{2,0,1,1,0}}};
    const int ys[2][2][5] = {{{0,47,0,47,84},{0,0,0,52,52}},{{0,52,0,52,84},{0,0,0,52,84}}};
    const int heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,widths[v]*z));
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view,ids[j]);
            int col = cols[span][dense][j], x = (col ? first[v]+2+(col==2 ? other[v]+2 : 0) : 0)*z;
            int y = ys[span][dense][j]*z, w = (col ? other[v] : first[v])*z;
            if (j == 1) {
                w = 120*z;
                if (auto_margin) x += (first[v]-120)*z;
                x += offsets == 1 ? -10*z : offsets == 2 ? first[v]*z/10 : 10*z;
                if (offsets == 2) y += span ? (dense ? 16 : 12)*z :
                                      dense ? (z == 1 ? 10 : 19) : (z == 1 ? 7 : 13);
                else y += offsets == 1 ? -7*z : 7*z;
            }
            if (box->x != x || box->y != y || box->w != w)
                fprintf(stderr,"relative dense%d content%d off%d span%d auto%d v%d z%d %s %d,%d %d expected %d,%d %d\n",
                        dense,content,offsets,span,auto_margin,v,z,ids[j],box->x,box->y,box->w,x,y,w);
            assert(box->x == x && box->y == y && box->w == w && box->h == heights[j]*z);
        }
        assert(fill(view,"g")->h == (span ? 144 : dense ? 130 : 144)*z);
    }
    sb_view_destroy(view);
}

static void mixed_relative_edges(int dense, int content, int auto_height) {
    char html[1300];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;grid-template-columns:%s;"
        "column-gap:2px;row-gap:4px;font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style>"
        "<div id=g><div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='%swidth:120px;margin-left:auto;margin-right:4px;"
        "padding-left:7px;padding-right:3px;border:2px solid;position:relative;left:10px;top:7px'>WWWWWWWWWW</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr",
        auto_height ? "" : "height:20px;");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,604*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        assert(a->x == 404*z && a->w == 200*z && b->x == 72*z && b->w == 134*z &&
               b->y == (dense ? 7 : auto_height ? 57 : 52)*z &&
               b->h == (auto_height ? (dense ? 48 : 30) : 24)*z && c->x == 202*z && c->y == 0 &&
               fill(view,"g")->h == (dense ? 130 : 144)*z);
    }
    sb_view_destroy(view);
}

static void mixed_relative_link_hit(int auto_height) {
    char html[1100];
    int n = snprintf(html,sizeof html, "<style>body{margin:0}#g{display:grid;grid-template-columns:1fr 1fr 1fr;"
        "column-gap:2px;row-gap:4px;background:red}#g>div,#g>a{background:blue;display:block}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<a id=b href=target style='width:120px;%sposition:relative;left:10px;top:7px'></a>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        auto_height ? "" : "height:20px;");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,214*z));
        const sb_command *b = fill(view,"b");
        assert(b->x == 10*z && b->y == (auto_height ? 59 : 54)*z && b->w == 120*z &&
               b->h == (auto_height ? 28 : 20)*z);
        size_t hit = sb_view_link_at(view,125*z,(auto_height ? 83 : 60)*z);
        assert(hit && !strcmp(sb_view_link_href(view,hit),"target"));
        assert(!sb_view_link_at(view,5*z,(auto_height ? 53 : 50)*z));
    }
    sb_view_destroy(view);
}

static void mixed_relative_subunit(int content) {
    char html[1200];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;justify-content:end;grid-template-columns:%s;"
        "column-gap:2px;row-gap:4px;background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='width:120px;height:20px;position:relative;left:10px;top:7px'></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        content ? "minmax(min-content,.25fr) .25fr .25fr" : ".25fr .25fr .25fr");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,304*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c"), *e = fill(view,"e");
        assert(a->x == 259*z && a->w == 45*z && b->x == 100*z && b->y == 54*z && b->w == 120*z &&
               c->x == 212*z && e->x == 90*z);
    }
    sb_view_destroy(view);
}

static void mixed_relative_auto_height(int dense, int content, int mode, int auto_width) {
    const char *rules[] = {"", "align-self:start", "align-self:end", "align-self:center", "height:50%"};
    char html[1500];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;grid-template-columns:%s;"
        "column-gap:2px;row-gap:4px;font-size:10px;line-height:10px;background:red}#g>div{background:blue}</style>"
        "<div id=g><div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='position:relative;%sleft:10px;top:%s;%s'>"
        "WWWWWWWWWWWWWWWWWWWW<span>WWWWWWWWWWWWWWWWWWWW</span></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr",
        auto_width ? "" : "width:120px;", mode == 5 ? "20%" : "7px", rules[mode == 5 ? 0 : mode]);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    const int heights[2][6] = {{28,10,10,10,14,28},{48,10,10,10,24,48}};
    const int tops[2][6] = {{59,59,77,68,59,58},{7,7,45,26,7,10}};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,214*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        int top = mode == 5 && z == 2 ? (dense ? 19 : 115) : tops[dense][mode]*z;
        int first = auto_width ? 200 : 120, other = auto_width ? 5 : 45;
        if (a->x != (first+other+4)*z || b->y != top || b->h != heights[dense][mode]*z)
            fprintf(stderr,"relative auto dense%d content%d mode%d z%d a x%d b %d/%d expected x%d %d/%d\n",
                    dense,content,mode,z,a->x,b->y,b->h,(first+other+4)*z,top,heights[dense][mode]*z);
        assert(a->x == (first+other+4)*z && a->w == other*z && b->x == 10*z && b->w == first*z &&
               b->y == top && b->h == heights[dense][mode]*z && c->x == (first+2)*z &&
               fill(view,"g")->h == (dense ? 130 : 144)*z);
    }
    sb_view_destroy(view);
}

static void mixed_flex_ch_sizes(int dense, int content, int mode, int span) {
    const char *rules[] = {"width:24ch", "min-width:24ch", "min-width:24ch;max-width:80px", "width:24ch;max-width:80px"};
    char html[1500];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:grid;grid-auto-flow:%s;grid-template-columns:%s;"
        "column-gap:2px;row-gap:4px;font-family:Times New Roman;font-size:10px;line-height:10px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;%s%s'>00000000000000000000<span>00000000000000000000</span></div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>",
        dense ? "row dense" : "row", content ? "minmax(min-content,1fr) 1fr 1fr" : "1fr 1fr 1fr",
        rules[mode], span ? ";grid-row:span 2" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    const int widths[] = {214,304,604}, first120[] = {120,120,200}, other120[] = {45,90,200};
    const int first80[] = {80,100,200}, other80[] = {65,100,200};
    const int first200[] = {200,200,200}, other200[] = {5,50,200};
    const int cols[2][2][5] = {{{2,0,1,1,0},{2,0,1,0,1}},{{2,0,1,1,1},{2,0,1,1,0}}};
    const int ys[2][2][5] = {{{0,47,0,47,84},{0,0,0,52,52}},{{0,52,0,52,84},{0,0,0,52,84}}};
    const int heights[] = {80,20,30,10,60};
    const char *ids[] = {"a","b","c","d","e"};
    for (int v = 0; v < 3; ++v) for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,widths[v]*z));
        int first = mode == 3 ? first80[v] : content && mode == 1 ? first200[v] : first120[v];
        int other = mode == 3 ? other80[v] : content && mode == 1 ? other200[v] : other120[v];
        for (int j = 0; j < 5; ++j) {
            const sb_command *box = fill(view,ids[j]);
            int col = cols[span][dense][j], x = col ? first+2+(col==2 ? other+2 : 0) : 0;
            int w = col ? other : first;
            if (j == 1) w = mode == 0 ? 120 : mode == 2 ? 120 : mode == 3 ? 80 : first;
            if (box->x != x*z || box->y != ys[span][dense][j]*z || box->w != w*z)
                fprintf(stderr,"ch dense%d content%d mode%d span%d v%d z%d %s %d,%d %d expected %d,%d %d\n",
                        dense,content,mode,span,v,z,ids[j],box->x,box->y,box->w,x*z,ys[span][dense][j]*z,w*z);
            assert(box->x == x*z && box->y == ys[span][dense][j]*z && box->w == w*z && box->h == heights[j]*z);
        }
    }
    sb_view_destroy(view);
}

static void mixed_flex_inherited_ch(void) {
    const char html[] = "<style>body{margin:0}#g{display:grid;min-width:24ch;grid-template-columns:1fr 1fr 1fr;"
        "column-gap:2px;row-gap:4px;font-family:Times New Roman;font-size:10px;line-height:10px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;min-width:inherit;font-size:20px'>0000000000</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>";
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,sizeof html - 1));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,214*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b"), *c = fill(view,"c");
        assert(a->x == 169*z && a->w == 45*z && b->x == 0 && b->w == 120*z &&
               c->x == 122*z && c->w == 45*z);
    }
    sb_view_destroy(view);
}


static void mixed_flex_inherited_ch_width(void) {
    const char html[] = "<style>body{margin:0}#g{display:grid;width:24ch;grid-template-columns:1fr 1fr 1fr;"
        "column-gap:2px;row-gap:4px;font-family:Times New Roman;font-size:10px;line-height:10px;"
        "background:red}#g>div{background:blue}</style><div id=g>"
        "<div id=a style='grid-row:span 2;grid-column:3;height:80px'></div>"
        "<div id=b style='height:20px;width:inherit;font-size:20px'>0000000000</div>"
        "<div id=c style='grid-row:1;grid-column:2;height:30px'></div>"
        "<div id=d style='height:10px'></div><div id=e style='grid-row:span 2;height:60px'></div></div>";
    sb_view *view = sb_view_create(scaled_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,sizeof html - 1));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,214*z));
        const sb_command *b = fill(view,"b"), *grid = fill(view,"g");
        assert(grid->w == 120*z && b->x == 0 && b->w == 120*z && b->y == 47*z);
    }
    sb_view_destroy(view);
}

int main(void) {
    variable_auto_flow();
    for (int reverse = 0; reverse < 2; ++reverse)
        for (int dense = 0; dense < 2; ++dense) check(reverse, dense);
    leading_default_auto(0);
    leading_default_auto(1);
    for (int dense = 0; dense < 2; ++dense)
        for (int text = 0; text < 2; ++text)
            for (int unequal = 0; unequal < 2; ++unequal) automatic_content_flex_columns(dense, text, unequal);
    for (int pattern = 0; pattern < 3; ++pattern)
        for (int dense = 0; dense < 2; ++dense)
            for (int v = 0; v < 2; ++v) automatic_column_patterns(dense, pattern, 0, v);
    for (int dense = 0; dense < 2; ++dense) automatic_column_patterns(dense, 1, 1, 0);
    for (int dense = 0; dense < 2; ++dense)
        for (int released = 0; released < 2; ++released)
            for (int alignment = 0; alignment < (released ? 2 : 3); ++alignment)
                for (int full = 0; full < 2; ++full)
                    for (int content = 0; content < 2; ++content)
                        automatic_content_subunit(dense, released, alignment, full, content);
    for (int dense = 0; dense < 2; ++dense)
        for (int content = 0; content < 2; ++content)
            for (int mode = 0; mode < 5; ++mode)
                for (int align = 0; align < 3; ++align)
                    for (int span = 0; span < 2; ++span)
                        for (int empty = 0; empty < 2; ++empty)
                            mixed_flex_fixed_item(dense,content,mode,align,span,empty);
    mixed_flex_inherited_ch_width();
    mixed_flex_inherited_ch();
    for (int dense = 0; dense < 2; ++dense)
        for (int content = 0; content < 2; ++content)
            for (int mode = 0; mode < 4; ++mode)
                for (int span = 0; span < 2; ++span) mixed_flex_ch_sizes(dense,content,mode,span);
    for (int dense = 0; dense < 2; ++dense)
        for (int content = 0; content < 2; ++content)
            for (int mode = 0; mode < 6; ++mode)
                for (int width = 0; width < 2; ++width) mixed_relative_auto_height(dense,content,mode,width);
    mixed_relative_link_hit(0);
    mixed_relative_link_hit(1);
    mixed_relative_subunit(0);
    mixed_relative_subunit(1);
    for (int dense = 0; dense < 2; ++dense)
        for (int content = 0; content < 2; ++content)
            for (int height = 0; height < 2; ++height) mixed_relative_edges(dense,content,height);
    for (int dense = 0; dense < 2; ++dense)
        for (int content = 0; content < 2; ++content)
            for (int offsets = 0; offsets < 4; ++offsets)
                for (int span = 0; span < 2; ++span)
                    for (int margin = 0; margin < 2; ++margin) mixed_relative_item(dense,content,offsets,span,margin);
    for (int content = 0; content < 2; ++content)
        for (int mode = 0; mode < 3; ++mode) mixed_flex_auto_margin_edges(content,mode);
    for (int dense = 0; dense < 2; ++dense)
        for (int content = 0; content < 2; ++content)
            for (int mode = 0; mode < 4; ++mode)
                for (int span = 0; span < 2; ++span) mixed_flex_auto_margins(dense,content,mode,span);
    mixed_flex_negative_alignment(0);
    mixed_flex_negative_alignment(1);
    mixed_flex_margins_subunit(0);
    mixed_flex_margins_subunit(1);
    for (int content = 0; content < 2; ++content)
        for (int mode = 0; mode < 4; ++mode) {
            if (mode < 3) mixed_flex_margin_edges(content,mode);
            for (int large = 0; large < 2; ++large) mixed_flex_negative_margins(content,mode,large);
        }
    for (int dense = 0; dense < 2; ++dense)
        for (int content = 0; content < 2; ++content)
            for (int mode = 0; mode < 6; ++mode)
                for (int align = 0; align < (mode == 2 || mode == 3 ? 3 : 1); ++align)
                    for (int span = 0; span < 2; ++span) mixed_flex_margins(dense,content,mode,align,span);
    mixed_flex_empty_edges(0);
    mixed_flex_empty_edges(1);
    mixed_flex_edges_subunit(0);
    mixed_flex_edges_subunit(1);
    mixed_flex_edge_control(0);
    mixed_flex_edge_control(1);
    for (int dense = 0; dense < 2; ++dense)
        for (int content = 0; content < 2; ++content)
            for (int mode = 0; mode < 9; ++mode)
                for (int align = 0; align < ((mode >= 2 && mode <= 4) || mode == 8 ? 3 : 1); ++align)
                    for (int span = 0; span < 2; ++span) mixed_flex_edges(dense,content,mode,align,span);
    for (int content = 0; content < 2; ++content)
        for (int minimum = 0; minimum < 2; ++minimum) mixed_flex_zero_item(content, minimum);
    mixed_flex_fixed_subunit(0);
    mixed_flex_fixed_subunit(1);
    mixed_flex_empty_minimum(0);
    mixed_flex_empty_minimum(1);
    for (int dense = 0; dense < 2; ++dense)
        for (int content = 0; content < 2; ++content)
            for (int mode = 0; mode < 4; ++mode)
                for (int span = 0; span < 2; ++span) mixed_flex_item_limits(dense, content, mode, span);
    mixed_min_content_boundaries();
    for (int dense = 0; dense < 2; ++dense)
        for (int mode = 0; mode < 4; ++mode)
            for (int span = 0; span < 2; ++span)
                for (int text = 0; text < 3; ++text) mixed_flex_min_content(dense, mode, span, text);
    percent_flex_minimum_gap();
    for (int dense = 0; dense < 2; ++dense)
        for (int percent = 0; percent < 2; ++percent)
            for (int subunit = 0; subunit < 2; ++subunit) fractional_flex_minimum(dense, percent, subunit);
    subunit_column_span();
    automatic_content_subunit_rounding();
    automatic_content_flex_floor_leading();
    for (int dense = 0; dense < 2; ++dense)
        for (int mode = 0; mode < 6; ++mode)
            for (int span = 0; span < 2; ++span) automatic_content_flex_floor(dense, mode, span);
    automatic_column_pattern_units();
    automatic_column_pattern_leading();
    automatic_column_pattern_boundaries();
    automatic_pattern_leading();
    automatic_pattern_unit_items();
    automatic_pattern_boundaries();
    automatic_major_content_rows(0);
    automatic_major_content_rows(1);
    for (int fixed = 0; fixed < 2; ++fixed)
        for (int dense = 0; dense < 2; ++dense) automatic_content_dense_holes(dense, fixed);
    for (int pattern = 0; pattern < 3; ++pattern)
        for (int dense = 0; dense < 2; ++dense)
            for (int v = 0; v < 2; ++v) automatic_content_patterns(dense, pattern, v);
    for (int transpose = 0; transpose < 2; ++transpose)
        for (int major = 0; major < 2; ++major) leading_boundary(transpose, major);
    for (int transpose = 0; transpose < 2; ++transpose)
        for (int dense = 0; dense < 2; ++dense) {
            leading_both(transpose, dense);
            leading_partial(transpose, dense);
            leading_auto_span(transpose, dense);
        }
    locked_major_boundary(0);
    locked_major_boundary(1);
    for (int transpose = 0; transpose < 2; ++transpose)
        for (int dense = 0; dense < 2; ++dense) {
            locked_major_spans(transpose, dense);
            locked_major_start_line(transpose, dense);
        }
    automatic_major_boundary(0);
    automatic_major_boundary(1);
    for (int transpose = 0; transpose < 2; ++transpose)
        for (int dense = 0; dense < 2; ++dense) {
            automatic_major_spans(transpose, dense);
            automatic_major_only(transpose, dense);
        }
    definite_minor_major_boundary(0);
    definite_minor_major_boundary(1);
    for (int transpose = 0; transpose < 2; ++transpose)
        for (int dense = 0; dense < 2; ++dense) {
            definite_minor_spans(transpose, dense);
            definite_minor_extension(transpose, dense);
        }
    locked_span_eight(0);
    locked_span_eight(1);
    for (int transpose = 0; transpose < 2; ++transpose)
        for (int dense = 0; dense < 2; ++dense) {
            locked_auto_spans(transpose, dense);
            locked_span_hole(transpose, dense);
        }
    column_flow_units_all(0);
    column_flow_units_all(1);
    for (int reverse = 0; reverse < 2; ++reverse)
        for (int dense = 0; dense < 2; ++dense) column_flow_units(reverse, dense);
    for (int dense = 0; dense < 2; ++dense)
        for (int late = 0; late < 2; ++late)
            for (int implicit = 0; implicit < 2; ++implicit) column_flow_rectangles(dense, late, implicit);
    column_eight_rows();
    column_pure_spans(0, 0);
    column_pure_spans(1, 0);
    column_pure_spans(0, 1);
    column_pure_spans(1, 1);
    for (int automatic = 0; automatic < 2; ++automatic)
        for (int dense = 0; dense < 2; ++dense)
            for (int auto_columns = 0; auto_columns < 2; ++auto_columns)
                column_flow_spans(automatic, dense, auto_columns);
    for (int mode = 0; mode < 4; ++mode)
        for (int first_double = 0; first_double < 2; ++first_double) flexible_unequal(mode, first_double);
    for (int mode = 0; mode < 6; ++mode) flexible_minimum(mode);
    for (int repeat = 0; repeat < 2; ++repeat)
        for (int text = 0; text < 2; ++text)
            for (int definite = 0; definite < 2; ++definite) flexible_columns(repeat, text, definite);
    automatic_span_implicit_columns();
    automatic_spans_only(0);
    automatic_spans_only(1);
    automatic_spans(0);
    automatic_spans(1);
    spanning_content_rows();
    definite_spans(0);
    definite_spans(1);
    eight_columns();
    mixed_locks_without_definite(0);
    mixed_locks_without_definite(1);
    all_kinds(0);
    all_kinds(1);
    slot_skips_reserved(0);
    slot_skips_reserved(1);
    slot_and_definite(0);
    slot_and_definite(1);
    slot_only(0);
    slot_only(1);
    line_only(0);
    line_only(1);
    implicit_column(0);
    implicit_column(1);
    puts("mixed explicit and automatic grid placement passed"); return 0;
}
