#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Times New Roman at 20px: digits are 10px, spaces are 5px. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    int width = 0;
    for (const char *p = text; *p; ++p) width += *p == ' ' ? size / 4 : size / 2;
    return (sb_metrics){width, size, 0};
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

/* Text block: min-content 50px, max-content 105px. */
static void cards(int mode) {
    const int widths[] = {220,150,70,40,200,140,220,220,40,40,40,220,220,220};
    const char *rules[] = {"", "", "", "", "flex:1", "flex:1;min-width:0", "flex:0 1 70px", "max-width:60px", "overflow:clip", "overflow:hidden", "white-space:nowrap", "width:min-content", "width:max-content", "width:fit-content"};
    char html[1500];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:flex;gap:10px;flex-wrap:wrap;align-content:start;"
        "font-family:Times New Roman;font-size:20px;line-height:20px;background:red}"
        "#g>div{background:blue;%s}</style><div id=g>"
        "<div id=a><div>00000 00000</div></div><div id=b><div>00000 00000</div></div>"
        "<div id=c><div>00000 00000</div></div></div>",rules[mode]);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    const char *ids[] = {"a","b","c"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,widths[mode]*z));
        for (int i = 0; i < 3; ++i) {
            const sb_command *box = fill(view,ids[i]);
            int w = mode <= 1 || mode == 10 || mode >= 12 ? 105 : mode == 2 || mode == 6 ? 70 :
                    mode == 3 || mode == 8 || mode == 11 ? 50 : mode == 5 || mode == 9 ? 40 : 60;
            int h = mode <= 1 || mode == 10 || mode >= 12 ? 20 : 40;
            int row = mode == 0 || mode == 6 || mode >= 12 ? (i == 2 ? 1 : 0) :
                      mode == 1 || mode == 2 || mode == 3 || (mode >= 8 && mode <= 10) ? i : 0;
            int x = mode == 0 || mode >= 12 ? (i == 1 ? 115 : 0) : mode == 11 ? i*60 : mode == 6 ? (i == 1 ? 80 : 0) :
                    mode == 4 || mode == 7 ? i*70 : mode == 5 ? i*50 : 0;
            int y = row*(h+10);
            if (box->x != x*z || box->y != y*z || box->w != w*z || box->h != h*z)
                fprintf(stderr,"text cards mode%d z%d %s %d,%d %dx%d expected %d,%d %dx%d\n",
                        mode,z,ids[i],box->x,box->y,box->w,box->h,x*z,y*z,w*z,h*z);
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
        const int total[] = {50,80,140,140,40,40,90,40,140,140,80,40,50,50};
        assert(fill(view,"g")->h == total[mode]*z);
    }
    sb_view_destroy(view);
}

/* Multiple block children contribute the maximum of their intrinsic widths. */
static void cards_description(int narrow) {
    const char html[] = "<style>body{margin:0}#g{display:flex;gap:10px;flex-wrap:wrap;align-content:start;"
        "font-family:Times New Roman;font-size:20px;line-height:20px;background:red}#g>div{background:blue}</style>"
        "<div id=g><div id=a><div>00000 <span>00000</span></div><div>0000000</div></div>"
        "<div id=b><div>00000 <span>00000</span></div><div>0000000</div></div>"
        "<div id=c><div>00000 <span>00000</span></div><div>0000000</div></div></div>";
    sb_view *view = sb_view_create(measure,NULL,NULL);
    assert(view && !sb_view_load_html(view,html,sizeof html - 1));
    const char *ids[] = {"a","b","c"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,(narrow ? 60 : 220)*z));
        for (int i = 0; i < 3; ++i) {
            const sb_command *box = fill(view,ids[i]);
            int x = narrow ? 0 : (i == 1 ? 115 : 0), y = narrow ? i*70 : (i == 2 ? 50 : 0);
            assert(box->x == x*z && box->y == y*z && box->w == (narrow ? 70 : 105)*z &&
                   box->h == (narrow ? 60 : 40)*z);
        }
        assert(fill(view,"g")->h == (narrow ? 200 : 90)*z);
    }
    sb_view_destroy(view);
}

static void unsupported_text_blocks(void) {
    const char *inner[] = {
        "<div style='width:50%'>00000 00000</div>",
        "<div style='padding-left:5%'>00000 00000</div>",
        "<div style='margin-left:10%'>00000 00000</div>",
        "<div style='white-space:pre'>00000 00000</div>",
        "<div style='float:left'>00000 00000</div>",
        "<div><span style='font-size:30px'>00000</span> 00000</div>",
        "<div><div>00000 00000</div></div>",
        "<div style='min-width:50%'>00000 00000</div>",
        "<div style='max-width:50%'>00000 00000</div>",
        "<div style='margin-left:auto'>00000 00000</div>",
        "<div style='position:relative'>00000 00000</div>"
    };
    for (int i = 0; i < 11; ++i) {
        char html[800];
        int n = snprintf(html,sizeof html,
            "<style>body{margin:0}#g{display:flex;gap:10px;flex-wrap:wrap;font-size:20px;line-height:20px}"
            "#g>div{background:blue}</style><div id=g><div id=a>%s</div><div id=b>%s</div></div>",inner[i],inner[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = sb_view_create(measure,NULL,NULL);
        assert(view && !sb_view_load_html(view,html,(size_t)n) && !sb_view_layout(view,220));
        assert(fill(view,"a")->w == 220);
        assert(!sb_view_set_zoom(view,200));
        sb_view_destroy(view);
    }
}

/* Mixed fixed and text blocks, with fixed child edges, form a card. */
static void mixed_cards(int mode) {
    const int widths[] = {252,80,60,200,60,252,80,252,252,228};
    const char *rules[] = {"", "", "", "flex:1", "min-width:0", "", "", "", "", ""};
    char title[256];
    int tn = snprintf(title,sizeof title,
        "<div style='padding-left:4px;padding-right:4px;border:1px solid;"
        "margin-left:%dpx;margin-right:%dpx;%s'>00000 00000</div>",
        mode == 9 ? -3 : 3, mode == 9 ? -3 : 3, mode == 6 ? "min-width:90px" : mode == 7 ? "max-width:60px" :
        mode == 8 ? "box-sizing:border-box;max-width:60px" : "");
    assert(tn > 0 && (size_t)tn < sizeof title);
    const char *pic = "<div style='width:70px;height:10px'></div>";
    char html[1800];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:flex;gap:10px;flex-wrap:wrap;align-content:start;"
        "font-family:Times New Roman;font-size:20px;line-height:20px;background:red}"
        "#g>div{background:blue;%s}</style><div id=g>"
        "<div id=a>%s%s</div><div id=b>%s%s</div><div id=c>%s%s</div></div>",rules[mode],
        mode == 5 ? title : pic, mode == 5 ? pic : title,
        mode == 5 ? title : pic, mode == 5 ? pic : title,
        mode == 5 ? title : pic, mode == 5 ? pic : title);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure,NULL,NULL);
    assert(view && !sb_view_load_html(view,html,(size_t)n));
    const char *ids[] = {"a","b","c"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,widths[mode]*z));
        for (int j = 0; j < 3; ++j) {
            const sb_command *box = fill(view,ids[j]);
            int w = mode == 9 ? 109 : mode == 0 || mode == 5 ? 121 : mode == 1 ? 80 : mode == 2 ? 70 :
                    mode == 3 ? (j == 2 ? 200 : 95) : mode == 6 ? 106 : mode == 7 ? 76 : mode == 8 ? 70 : 60;
            int h = mode == 0 || mode == 5 || mode == 9 || (mode == 3 && j == 2) ? 32 : 52;
            int x = mode == 9 ? (j == 1 ? 119 : 0) : mode == 0 || mode == 5 ? (j == 1 ? 131 : 0) : mode == 3 && j == 1 ? 105 : mode == 7 ? j*86 : mode == 8 ? j*80 : 0;
            int y = mode == 0 || mode == 5 || mode == 9 ? (j == 2 ? 42 : 0) : mode == 3 ? (j == 2 ? 62 : 0) : mode >= 7 ? 0 : j*62;
            if (box->x != x*z || box->y != y*z || box->w != w*z || box->h != h*z)
                fprintf(stderr,"mixed cards mode%d z%d %s %d,%d %dx%d expected %d,%d %dx%d\n",
                        mode,z,ids[j],box->x,box->y,box->w,box->h,x*z,y*z,w*z,h*z);
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
        }
        const int total[] = {74,176,176,94,176,74,176,52,52,74};
        assert(fill(view,"g")->h == total[mode]*z);
    }
    sb_view_destroy(view);
}

int main(void) {
    for (int mode = 0; mode < 10; ++mode) mixed_cards(mode);
    unsupported_text_blocks();
    cards_description(0);
    cards_description(1);
    for (int mode = 0; mode < 14; ++mode) cards(mode);
    puts("text block flex cards passed");
    return 0;
}
