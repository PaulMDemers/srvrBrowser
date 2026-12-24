#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * size / 2, size, 0};
}

static const sb_command *fill(const sb_view *view, const char *id) {
    for (size_t n = 0; n < view->doc.count; ++n)
        if (!strcmp(view->doc.nodes[n].id, id))
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL)
                    return &view->layout.commands[i];
    assert(!"missing card fill");
    return NULL;
}

/* Chrome: fixed-size block content determines the card's intrinsic width. */
static void cards(int mode, int nested) {
    const int widths[] = {220,160,70,170,220,70,220,220,70,220,220,220,200,220,220};
    const char *styles[] = {"", "", "", "min-width:0", "", "overflow:hidden", "flex-grow:1", "", "overflow:clip", "min-width:120px", "max-width:50px", "flex:1", "flex:1;min-width:0", "flex:0 1 50px", "flex:0 1 50px;min-width:0"};
    char html[2048];
    const char *inner = nested == 1 ?
        "<div style='width:70px;height:40px;padding-left:7px;padding-right:3px;"
        "margin-left:3px;margin-right:3px;border:2px solid;box-sizing:content-box'></div>" :
        nested == 2 ? "<div style='width:90px;height:30px'>hello</div><div style='width:50px;height:10px'></div>" :
                      "<div style='width:90px;height:40px'></div>";
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:flex;gap:10px;flex-wrap:%s;%salign-content:start;"
        "justify-content:%s;background:red}#g>div{background:blue;%s}</style><div id=g>"
        "<div id=a>%s</div><div id=b>%s</div><div id=c>%s</div></div>",
        mode == 3 ? "nowrap" : mode == 7 ? "wrap-reverse" : "wrap",
        mode == 7 ? "flex-direction:row-reverse;" : "", mode == 4 ? "center" : mode == 7 ? "flex-start" : "start",
        styles[mode], inner, inner, inner);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    const char *ids[] = {"a","b","c"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,widths[mode]*z));
        for (int i = 0; i < 3; ++i) {
            const sb_command *box = fill(view,ids[i]);
            int w = mode == 12 ? 60 : mode == 3 || mode == 10 || mode == 14 ? 50 : mode == 5 ? 70 : mode == 9 ? 120 :
                    (mode == 6 || mode == 11) ? (i == 2 ? 220 : 105) : 90;
            int x = mode == 12 ? i*70 : mode == 3 || mode == 10 || mode == 14 ? i*60 : mode == 7 ? (i == 1 ? 30 : 130) : (mode == 6 || mode == 11) ? (i == 1 ? 115 : 0) :
                    mode == 4 ? (i == 2 ? 65 : 15+i*100) :
                    (mode == 0 || mode == 13) && i == 1 ? 100 : 0;
            int row = mode == 3 || mode == 10 || mode == 12 || mode == 14 ? 0 : mode == 7 ? (i == 2 ? 0 : 1) :
                      mode == 0 || mode == 4 || mode == 6 || mode == 11 || mode == 13 ? (i == 2 ? 1 : 0) : i;
            int height = nested == 1 ? 44 : 40;
            int y = row * (height + 10);
            if (box->x != x*z || box->y != y*z || box->w != w*z || box->h != height*z)
                fprintf(stderr,"cards mode%d nested%d z%d %s %d,%d %dx%d expected %d,%d %dx%d\n",
                        mode,nested,z,ids[i],box->x,box->y,box->w,box->h,x*z,y*z,w*z,height*z);
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == height*z);
        }
        int total = mode == 3 || mode == 10 || mode == 12 || mode == 14 ? (nested == 1 ? 44 : 40) :
                    (mode == 0 || mode == 4 || mode == 6 || mode == 7 || mode == 11 || mode == 13 ? 2 : 3)*(nested == 1 ? 44 : 40) +
                    (mode == 0 || mode == 4 || mode == 6 || mode == 7 || mode == 11 || mode == 13 ? 10 : 20);
        assert(fill(view,"g")->h == total*z);
    }
    sb_view_destroy(view);
}

/* Cyclic or complex block content still selects the existing fallback. */
static void unsupported_children(void) {
    const char *inner[] = {
        "<div style='width:50%;height:40px'></div>",
        "<div style='width:90px;height:40px;padding-left:10%'></div>",
        "<div style='width:90px;height:40px;float:left'></div>",
        "<div style='width:90px;height:40px'><div></div></div>",
        "<div style='width:90px;height:40px;position:relative'></div>"
    };
    for (int i = 0; i < 5; ++i) {
        char html[900];
        int n = snprintf(html,sizeof html,
            "<style>body{margin:0}#g{display:flex;flex-wrap:wrap;gap:10px}#g>div{background:blue}</style>"
            "<div id=g><div id=a>%s</div><div id=b>%s</div></div>",inner[i],inner[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = sb_view_create(measure, NULL, NULL);
        assert(view && !sb_view_load_html(view,html,(size_t)n) && !sb_view_layout(view,220));
        assert(fill(view,"a")->w == 220);
        assert(!sb_view_set_zoom(view,200));
        sb_view_destroy(view);
    }
}

static void text_overflow_minimum(int hidden) {
    char html[600];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:flex;font-size:10px;line-height:10px}"
        "#g>div{background:blue;overflow:%s}</style><div id=g>"
        "<div id=a>00000000000000000000</div><div id=b>00000000000000000000</div></div>",
        hidden ? "hidden" : "clip");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,100*z));
        const sb_command *a = fill(view,"a"), *b = fill(view,"b");
        int width = hidden ? 50 : 100;
        assert(a->x == 0 && a->w == width*z && b->x == width*z && b->w == width*z);
    }
    sb_view_destroy(view);
}

int main(void) {
    unsupported_children();
    text_overflow_minimum(0);
    text_overflow_minimum(1);
    for (int mode = 0; mode < 15; ++mode)
        for (int nested = 0; nested < 3; ++nested) cards(mode,nested);
    puts("fixed-block flex cards passed");
    return 0;
}
