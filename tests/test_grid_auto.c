#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx; return (sb_metrics){(int)strlen(text)*5, size, 0};
}
static sb_view *page(const char *html) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    return v;
}
static const sb_command *fill(const sb_view *v, const char *id) {
    for (size_t n=0; n<v->doc.count; ++n) if (!strcmp(v->doc.nodes[n].id,id))
        for (size_t i=0; i<v->layout.count; ++i)
            if (v->layout.commands[i].node==n && v->layout.commands[i].op==SB_FILL)
                return &v->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void pattern(void) {
    char html[2048];
    int n=snprintf(html,sizeof html,"<div style='display:grid;width:20px;height:200px;"
        "grid-template-columns:20px;grid-template-rows:10px;grid-auto-rows:10px 20px;"
        "row-gap:2px;align-content:stretch'>");
    assert(n>0); size_t used=(size_t)n;
    for (int i=0;i<10;++i) {
        n=snprintf(html+used,sizeof html-used,"<div id=n%d style='background:red'></div>",i);
        assert(n>0 && (size_t)n<sizeof html-used); used+=(size_t)n;
    }
    assert(used+sizeof "</div>"<=sizeof html); strcpy(html+used,"</div>");
    sb_view *v=page(html);
    for (int z=1;z<=2;++z) {
        assert(!sb_view_set_zoom(v,100*z)); int y=0;
        for(int i=0;i<10;++i) {
            char id[12]; snprintf(id,sizeof id,"n%d",i);
            int h=(i==0 || i%2==1 ? 10:20)*z;
            const sb_command *c=fill(v,id); assert(c->y==y && c->h==h && c->w==20*z);
            y+=h+2*z;
        }
    }
    sb_view_destroy(v);
}
static void percent_and_columns(void) {
    const char *html="<div style='display:grid;width:100px;height:100px;grid-auto-columns:25%;"
        "grid-auto-rows:20%;gap:2px;justify-content:end;align-content:start'>"
        "<div id=a style='background:red'></div><div id=b style='background:blue'></div>"
        "<div id=c style='background:green'></div></div>";
    sb_view *v=page(html);
    for(int z=1;z<=2;++z) {
        assert(!sb_view_set_zoom(v,z*100));
        const sb_command *a=fill(v,"a"),*b=fill(v,"b"),*c=fill(v,"c");
        assert(a->x==75*z && a->w==25*z && a->y==0 && a->h==20*z);
        assert(b->y==22*z && b->h==20*z && c->y==44*z && c->h==20*z);
    }
    sb_view_destroy(v);
    html="<div style='display:grid;width:100px;height:40px;grid-auto-columns:30px;"
        "grid-auto-rows:10px;justify-content:center;align-content:end'>"
        "<div id=a style='background:red'></div><div id=b style='background:blue'></div></div>";
    v=page(html);
    assert(fill(v,"a")->x==35 && fill(v,"a")->w==30 && fill(v,"a")->y==20 &&
           fill(v,"b")->y==30 && fill(v,"b")->h==10);
    sb_view_destroy(v);
}
static void explicit_and_implicit(void) {
    const char *html="<div style='display:grid;width:40px;height:100px;grid-template-columns:40px;"
        "grid-template-rows:1fr minmax(10px,1fr);grid-auto-columns:10px;grid-auto-rows:10px;"
        "row-gap:2px'><div id=a style='background:red'></div><div id=b style='background:blue'></div>"
        "<div id=c style='background:green'></div><div id=d style='background:purple'></div></div>";
    sb_view *v=page(html);
    const int y[]={0,39,78,90}, h[]={37,37,10,10}; const char *id[]={"a","b","c","d"};
    for(int i=0;i<4;++i) { const sb_command *c=fill(v,id[i]);
        assert(c->x==0 && c->w==40 && c->y==y[i] && c->h==h[i]); }
    sb_view_destroy(v);
}
/* Cyclic percentage tracks use auto sizing to determine the grid height,
 * then resolve percentages against that height for placement. */
static void cyclic_percent_rows(void) {
    const char *templates[] = {"", "grid-template-rows:1fr;"};
    const char *auto_rows[] = {"50%", "25%"};
    const int second_y[] = {15, 23};
    for (int i = 0; i < 2; ++i) {
        char html[768];
        int n = snprintf(html, sizeof html,
            "<div id=grid style='display:grid;width:30px;grid-template-columns:30px;"
            "grid-auto-rows:%s;%sbackground:#eee'>"
            "<div id=a style='height:10px;background:red'></div>"
            "<div id=b style='height:20px;background:blue'></div></div>",
            auto_rows[i], templates[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        assert(fill(view, "grid")->h == 30 && fill(view, "a")->y == 0 &&
               fill(view, "a")->h == 10 && fill(view, "b")->y == second_y[i] &&
               fill(view, "b")->h == 20);
        sb_view_destroy(view);
    }
}

static void fractional_gap(void) {
    const char html[] = "<div style='display:grid;width:20px;height:50px;"
        "grid-auto-rows:10px;row-gap:5%;align-content:start'>"
        "<div id=a style='background:red'></div><div id=b style='background:blue'></div>"
        "<div id=c style='background:green'></div><div id=d style='background:purple'></div></div>";
    const char *ids[] = {"a", "b", "c", "d"};
    const int y[][4] = {{0, 13, 25, 38}, {0, 25, 50, 75}};
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, 100 * zoom));
        for (int i = 0; i < 4; ++i) {
            const sb_command *item = fill(view, ids[i]);
            assert(item->y == y[zoom - 1][i] && item->h == 10 * zoom);
        }
    }
    sb_view_destroy(view);
}

static void minimum_height_fixed_tracks(void) {
    const char html[] = "<div id=grid style='display:grid;width:20px;min-height:40px;"
        "grid-auto-rows:3px 5px;align-content:stretch;background:#eee'>"
        "<div id=a style='background:red'></div><div id=b style='background:blue'></div>"
        "<div id=c style='background:green'></div></div>";
    sb_view *view = page(html);
    assert(fill(view, "grid")->h == 40 && fill(view, "a")->y == 0 &&
           fill(view, "a")->h == 3 && fill(view, "b")->y == 3 &&
           fill(view, "b")->h == 5 && fill(view, "c")->y == 8 &&
           fill(view, "c")->h == 3);
    sb_view_destroy(view);
}

static void implicit_overflow_rollback(void) {
    const char html[] = "<style>.grid{display:grid;width:30px;grid-auto-rows:10px}"
        "@media (min-width:200px){.grid{grid-auto-rows:10000px}}</style>"
        "<div class=grid><div></div><div></div><div></div><div></div><div></div>"
        "<div></div><div></div><div></div><div></div><div id=last style='min-height:0;background:red'>"
        "<div style='height:1000%'><div style='height:1000%'><div style='height:1000%'>"
        "<div style='height:1000%'><div style='height:1000%'><div style='height:1000%'>"
        "Keep</div></div></div></div></div></div></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 160));
    assert(fill(view, "last")->y == 90 && fill(view, "last")->h == 10 &&
           strstr(sb_view_text(view), "Keep"));
    size_t start = (size_t)(strstr(sb_view_text(view), "Keep") - sb_view_text(view));
    assert(!sb_view_select(view, start, start + 4));
    sb_command *commands = view->layout.commands;
    size_t count = view->layout.count, used = view->used;
    uint64_t generation = view->parses;
    assert(sb_view_layout(view, 220) == -1);
    assert(view->layout.commands == commands && view->layout.count == count &&
           view->layout.width == 160 && view->used == used && view->parses == generation &&
           fill(view, "last")->y == 90 && fill(view, "last")->h == 10 &&
           strstr(sb_view_text(view), "Keep"));
    size_t selected = 0;
    assert(sb_view_selection(view, &selected) && selected == 4);
    sb_view_destroy(view);
}

static void implicit_ranges(void) {
    /* Every occurrence grows separately, even beyond eight actual tracks. */
    const char *html = "<div style='display:grid;width:40px;height:150px;grid-auto-columns:40px;"
        "grid-auto-rows:minmax(10px,12px) minmax(10px,30px)'>"
        "<div></div><div></div><div></div><div></div><div></div><div></div><div></div><div></div>"
        "<div id=a style='background:red'></div><div id=b style='background:blue'></div></div>";
    sb_view *v = page(html);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, 100 * z));
        assert(fill(v,"a")->y == 120*z && fill(v,"a")->h == 12*z &&
               fill(v,"b")->y == 132*z && fill(v,"b")->h == 18*z);
    }
    sb_view_destroy(v);
    /* The cyclic caps use intrinsic content first. The container keeps that
     * size when the tracks shrink to their percentage ceilings. */
    html = "<div id=g style='display:grid;width:max-content;background:red;"
        "grid-auto-rows:minmax(5px,50%);grid-auto-columns:minmax(0,50%)'>"
        "<div id=a style='background:green'><div style='width:40px;height:30px'></div></div></div>";
    v = page(html);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, 100 * z));
        assert(fill(v,"g")->w == 40*z && fill(v,"g")->h == 30*z);
        assert(fill(v,"a")->w == 20*z && fill(v,"a")->h == 15*z);
    }
    sb_view_destroy(v);
}
int main(void) {
    pattern(); percent_and_columns(); explicit_and_implicit();
    cyclic_percent_rows(); fractional_gap(); minimum_height_fixed_tracks();
    implicit_overflow_rollback(); implicit_ranges();
    return 0;
}
