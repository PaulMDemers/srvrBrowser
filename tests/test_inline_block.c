#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t find_node(sb_view *v, const char *id) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing inline box");
    return 0;
}

/* The first link's border box is 20 by 16 including padding, the second
 * is transparent with two 2px margins, and the third box wraps at 44px.
 * Empty inline blocks share the bottom margin edge as a baseline. */
static void geometry(sb_view *v, int hidden, int width, int zoom, int density) {
    int s = zoom*density, stride = width*s+1;
    uint32_t pixels[257*112] = {0};
    struct desk_canvas canvas;
    assert(!sb_view_set_zoom(v,100*zoom) && !sb_view_layout(v,width*zoom));
    assert(!desk_canvas_init_scaled(&canvas,pixels,width*zoom,28*zoom,stride,density));
    for (int i = 0; i < 2; ++i) {
        canvas.clip = (struct desk_rect){i*13,0,i ? width*zoom-13 : 13,28*zoom};
        assert(!sb_srvrui_paint(v,&canvas,(struct desk_rect){0,0,width*zoom,28*zoom},0));
    }
    int wrap = !hidden && width < 64;
    int left = hidden ? 24 : wrap ? 0 : 44;
    int top = hidden ? 0 : wrap ? 16 : 8;
    for (int y = 0; y < 28*s; ++y) {
        for (int x = 0; x < width*s; ++x) {
            uint32_t expected = 0xffff00;
            if (!hidden && x < 20*s && y < 16*s)
                expected = x < s || y < s || x >= 19*s || y >= 15*s ? 0 : 0xff0000;
            if (x >= left*s && x < (left+20)*s && y >= top*s && y < (top+8)*s) expected = 0x0000ff;
            if (pixels[y*stride+x] != expected)
                fprintf(stderr,"hidden%d w%d z%d d%d at %d,%d got %06x expected %06x\n",
                        hidden,width,zoom,density,x,y,pixels[y*stride+x],expected);
            assert(pixels[y*stride+x] == expected);
        }
        assert(!pixels[y*stride+width*s]);
    }
    size_t first = find_node(v,"first"), second = find_node(v,"second");
    for (int y = 0; y < 28*zoom; ++y) for (int x = 0; x < width*zoom; ++x) {
        int second_x = hidden ? 2 : 22, second_y = hidden ? 0 : 8;
        size_t hit = !hidden && x < 20*zoom && y < 16*zoom ? first :
            x >= second_x*zoom && x < (second_x+20)*zoom &&
            y >= second_y*zoom && y < (second_y+8)*zoom ? second : 0;
        if (sb_view_link_at(v,x,y) != hit)
            fprintf(stderr, "hit at %d,%d hidden%d w%d z%d got %zu expected %zu\n",
                    x,y,hidden,width,zoom,sb_view_link_at(v,x,y),hit);
        assert(sb_view_link_at(v,x,y) == hit);
    }
}

static sb_metrics measure(void *ctx, int size, const char *s) {
    (void)ctx;
    return (sb_metrics){(int)strlen(s) * size / 2, size * 4 / 5, size / 5};
}
static const sb_command *word(sb_view *v, const char *s) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && !strcmp(c->text,s)) return c;
    }
    assert(!"missing word");
    return NULL;
}

/* Baseline from the second line, or the bottom margin edge when clipped.
 * The outer text moves down 5px in the clipped case. */
static void text_box(void) {
    const char html[] =
        "<style>body{margin:0;font-size:10px;line-height:10px}"
        "a{display:inline-block;padding:2px 3px;margin:1px auto;max-width:14px}"
        ".clip{overflow:hidden}.wide{max-width:40px}</style>"
        "X<a href=a id=box>  aa   bb </a>Y";
    sb_view *v = sb_view_create(measure,NULL,NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,60));
    size_t box = find_node(v,"box");
    const char *classes[] = {"","clip","wide",""};
    for (int i = 0; i < 4; ++i) {
        if (i) assert(!sb_document_update(v,box,classes[i],NULL));
        for (int z = 1; z <= 2; ++z) {
            int right = i == 2 ? 36 : 25;
            int outer = i == 2 ? 3 : i == 1 ? 18 : 13;
            assert(!sb_view_set_zoom(v,z*100) && !sb_view_layout(v,z*60));
            assert(!strcmp(sb_view_text(v),"Xaa bbY"));
            const sb_command *x = word(v,"X"), *y = word(v,"Y");
            const sb_command *a = word(v,"aa"), *b = word(v,"bb");
            assert(x->x == 0 && x->y == outer*z && y->x == right*z && y->y == outer*z);
            assert(a->x == 8*z && a->y == 3*z && a->text_offset == 1);
            assert(b->x == (i == 2 ? 23 : 8)*z && b->y == (i == 2 ? 3 : 13)*z);
            assert(b->text_offset == 4 && y->text_offset == 6);
            assert(sb_view_link_at(v,5*z,z) == box && sb_view_link_at(v,right*z-1,z) == box);
            assert(!sb_view_link_at(v,5*z,0) && !sb_view_link_at(v,right*z,z));
        }
    }
    sb_view_destroy(v);
}

/* Width shrinks to the available space, then stops at the longest word.
 * The empty box still contributes its padding and minimum width. */
static void shrink(void) {
    const char html[] =
        "<style>body{margin:0;font-size:10px;line-height:10px}"
        "a,i{display:inline-block;padding:2px;background:blue}i{min-width:6px}</style>"
        "<a id=label>abc de</a><i id=empty></i>";
    sb_view *v = sb_view_create(measure,NULL,NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)));
    for (int w = 10; w <= 60; ++w) {
        assert(!sb_view_layout(v,w));
        int expected = w < 19 ? 19 : w > 34 ? 34 : w;
        size_t label = find_node(v,"label"), empty = find_node(v,"empty");
        int seen = 0;
        for (size_t i = 0; i < v->layout.count; ++i) {
            const sb_command *c = &v->layout.commands[i];
            if (c->op != SB_FILL) continue;
            if (c->node == label) {
                assert(c->x == 0 && c->w == expected && c->h == (w < 34 ? 24 : 14));
                ++seen;
            }
            if (c->node == empty) {
                assert(c->x == (w < 44 ? 0 : 34) && c->w == 10 && c->h == 4);
                ++seen;
            }
        }
        assert(seen == 2);
    }
    sb_view_destroy(v);
}

static void alignment(void) {
    const char html[] =
        "<style>body{margin:0;font-size:10px;line-height:20px;vertical-align:top}"
        "a{display:inline-block;width:6px;height:4px;overflow:hidden}"
        "#t{vertical-align:inherit}#b{vertical-align:bottom}"
        "#tt{vertical-align:text-top}#tb{vertical-align:text-bottom}"
        "#move{vertical-align:var(--v,baseline)}.tall{height:28px}"
        ".up{--v:top}.down{--v:bottom}.reset{vertical-align:bottom!important;"
        "vertical-align:var(--missing)!important}</style>"
        "X<a href=a id=t></a><a href=b id=b></a><a href=c id=tt></a>"
        "<a href=d id=tb></a><a href=e id=move>q</a><br>Y";
    sb_view *v = sb_view_create(measure,NULL,NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,50));
    const char *classes[] = {"","up tall","down tall","reset",""};
    const char *ids[] = {"t","b","tt","tb","move"};
    size_t move = find_node(v,"move");
    for (int i = 0; i < 5; ++i) {
        if (i) assert(!sb_document_update(v,move,classes[i],NULL));
        int tall = i == 1 || i == 2, shift = i == 2 ? 8 : 0;
        int height = tall ? 28 : 20;
        int tops[] = {0,height-4,5+shift,11+shift,tall ? 0 : 9};
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v,z*100) && !sb_view_layout(v,z*50));
            assert(word(v,"X")->y == (5+shift)*z);
            assert(word(v,"Y")->y == (height+5)*z);
            for (int j = 0; j < 5; ++j) {
                size_t link = find_node(v,ids[j]);
                int size = j == 4 && tall ? 28 : 4;
                for (int y = 0; y < height*z; ++y) {
                    size_t expected = y >= tops[j]*z && y < (tops[j]+size)*z ? link : 0;
                    assert(sb_view_link_at(v,(5+j*6)*z,y) == expected);
                }
            }
        }
    }
    sb_view_destroy(v);
}

/* Parent baseline is 23px into the 40px line. Offsets use each box's
 * line height, except an inherited offset still refers to the parent. */
static void shifts(void) {
    const char html[] =
        "<style>body{margin:0;font-size:10px;line-height:40px;vertical-align:10%}"
        "a{display:inline-block;width:6px;height:4px;line-height:20px}"
        "#px{vertical-align:4px;vertical-align:5;vertical-align:normal}"
        "#em{vertical-align:-.5em}#rem{vertical-align:0.25rem}"
        "#percent{vertical-align:var(--step,20%)}.lower{--step:-25%}.bad{--step:broken}"
        "#inherit{vertical-align:inherit}#zero{vertical-align:top;vertical-align:0}"
        "#text{height:auto;vertical-align:25%;line-height:12px}"
        "</style>X<a href=a id=px></a><a href=b id=em></a><a href=c id=rem></a>"
        "<a href=d id=percent></a><a href=e id=inherit></a><a href=f id=zero></a>"
        "<a href=g id=text>q</a>";
    sb_view *v = sb_view_create(measure,NULL,NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,60));
    const char *classes[] = {"","lower","bad",""};
    const char *ids[] = {"px","em","rem","percent","inherit","zero","text"};
    for (int i = 0; i < 4; ++i) {
        if (i) assert(!sb_document_update(v,find_node(v,"percent"),classes[i],NULL));
        const int shifts[] = {4,-5,4,i == 1 ? -5 : i == 2 ? 0 : 4,4,0,3};
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v,z*100) && !sb_view_layout(v,z*60));
            assert(word(v,"X")->y == 15*z && word(v,"q")->y == 12*z);
            for (int j = 0; j < 7; ++j) {
                size_t link = find_node(v,ids[j]);
                int top = 23 - (j == 6 ? 9 : 4) - shifts[j], height = j == 6 ? 12 : 4;
                for (int y = 0; y < 40*z; ++y) {
                    size_t expected = y >= top*z && y < (top+height)*z ? link : 0;
                    assert(sb_view_link_at(v,(5+j*6)*z,y) == expected);
                }
            }
        }
    }
    sb_view_destroy(v);
}

/* SrvrUI's 16px atlas places the lowercase x nine pixels above the
 * baseline. At 200% zoom the 20px atlas scales that metric to 18px.
 * The child's own 30px font must not affect its midpoint. */
static void middle(void) {
    const char html[] =
        "<style>body{margin:0;line-height:0;font-size:16px}"
        "i,a{display:inline-block;width:12px;background:red;height:16px}"
        "a{font-size:30px;vertical-align:var(--edge,middle);height:13px;background:blue}"
        ".base{--edge:baseline}</style><i></i><a id=mid href=go></a>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,24));
    size_t mid = find_node(v,"mid");
    for (int state = 0; state < 3; ++state) {
        if (state) assert(!sb_document_update(v,mid,state == 1 ? "base" : "",NULL));
        for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
            int scale = z*d, top = state == 1 ? 3 : 5;
            uint32_t pixels[96*80] = {0};
            struct desk_canvas canvas;
            assert(!sb_view_set_zoom(v,z*100) && !sb_view_layout(v,z*24));
            assert(!desk_canvas_init_scaled(&canvas,pixels,24*z,20*z,24*scale,d));
            assert(!sb_srvrui_paint(v,&canvas,canvas.clip,0));
            for (int y = 0; y < 20*scale; ++y) {
                int inside = y >= top*scale && y < (top+13)*scale;
                assert(pixels[y*24*scale+12*scale] == (inside ? 0x0000ffu : 0xffffffu));
                assert(sb_view_link_at(v,12*z,y/d) == (inside ? mid : 0));
            }
        }
    }
    sb_view_destroy(v);
}

static void nested(void) {
    const char html[] =
        "<style>body{margin:0;font-size:10px;line-height:10px}"
        "a{display:inline-block;padding:2px;max-width:16px}"
        ".wide{max-width:50px}b{background:red;color:blue}.row{display:block}</style>"
        "X<a id=outer href=go><em>aa</em> <span id=inner><b>bb</b></span></a>Y";
    sb_view *v = sb_view_create(measure,NULL,NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,60));
    size_t outer = find_node(v,"outer"), inner = find_node(v,"inner");
    for (int i = 0; i < 3; ++i) {
        if (i) assert(!sb_document_update(v,outer,i == 1 ? "wide" : "",NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v,z*100) && !sb_view_layout(v,60*z));
            assert(v->doc.nodes[outer].style.display == SB_INLINE_BLOCK);
            assert(!strcmp(sb_view_text(v),"Xaa bbY"));
            const sb_command *a = word(v,"aa"), *b = word(v,"bb");
            assert(a->x == 7*z && a->y == 2*z && a->text_offset == 1);
            assert(b->x == (i == 1 ? 22 : 7)*z && b->y == (i == 1 ? 2 : 12)*z);
            assert(b->color == 0x0000ff && b->text_offset == 4);
            assert(word(v,"Y")->x == (i == 1 ? 34 : 25)*z && word(v,"Y")->y == b->y);
            assert(sb_view_link_at(v,b->x,b->y) == outer && sb_view_link_at(v,5*z,0) == outer);
        }
    }
    assert(!sb_document_update(v,inner,"row",NULL));
    assert(v->doc.nodes[outer].style.display == SB_INLINE);
    assert(!sb_document_update(v,inner,"",NULL));
    assert(v->doc.nodes[outer].style.display == SB_INLINE_BLOCK);
    const char br[] = "<style>body{margin:0;font-size:10px;line-height:10px}"
                      "div{display:inline-block;width:25px}</style>"
                      "X<div><span>first</span><br><span>last</span></div>Y";
    assert(!sb_view_set_zoom(v,100) && !sb_view_load_html(v,br,strlen(br)) && !sb_view_layout(v,60));
    assert(!strcmp(sb_view_text(v),"Xfirst\nlastY"));
    assert(word(v,"first")->y == 0 && word(v,"last")->y == 10);
    assert(word(v,"X")->y == 10 && word(v,"Y")->x == 30);
    sb_view_destroy(v);
}

/* Both links shrink around their items. Changing the first formatting
 * context swaps the item order without changing the outer line breaks. */
static void item_boxes(void) {
    const char html[] =
        "<style>body{margin:0;background:yellow;line-height:0}"
        "a{display:var(--mode,inline-grid);grid-template-columns:auto auto;"
        "padding:0 6px;gap:4px;height:16px;align-items:center;background:red;"
        "vertical-align:top;flex-direction:row-reverse}.flex{--mode:inline-flex}"
        ".paired{--mode:flex inline}.pairedgrid{--mode:inline grid}"
        "i,b{width:12px;height:8px;background:blue}b{height:12px;background:lime}</style>"
        "<a id=a href=a class=flex><i></i> <b></b></a><a id=b href=b><i></i><b></b></a>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,80));
    size_t links[] = {find_node(v,"a"),find_node(v,"b")};
    const char *classes[] = {"flex","","paired","pairedgrid","flex"};
    for (int state = 0; state < 5; ++state) {
        if (state) assert(!sb_document_update(v,links[0],classes[state],NULL));
        for (int z = 1; z <= 2; ++z) for (int width = 79; width <= 80; ++width) {
            assert(!sb_view_set_zoom(v,100*z) && !sb_view_layout(v,width*z));
            for (int density = 1; density <= 2; ++density) {
                uint32_t pixels[321*128] = {0};
                struct desk_canvas canvas;
                int scale = z*density, stride = width*scale+1;
                assert(!desk_canvas_init_scaled(&canvas,pixels,width*z,32*z,stride,density));
                assert(!sb_srvrui_paint(v,&canvas,(struct desk_rect){0,0,width*z,32*z},0));
                for (int y = 0; y < 32*scale; ++y) for (int x = 0; x < width*scale; ++x) {
                    int col = x/scale/40, row = y/scale/16;
                    int dx = x/scale%40, dy = y/scale%16;
                    int index = width == 80 ? col : row;
                    bool inside = width == 80 ? !row : !col;
                    if (!index && !(state % 2)) dx = 39-dx;
                    uint32_t expected = !inside ? 0xffff00 :
                        dx >= 6 && dx < 18 && dy >= 4 && dy < 12 ? 0x0000ff :
                        dx >= 22 && dx < 34 && dy >= 2 && dy < 14 ? 0x00ff00 : 0xff0000;
                    assert(pixels[y*stride+x] == expected);
                    assert(sb_view_link_at(v,x/density,y/density) == (inside ? links[index] : 0));
                }
            }
        }
    }
    sb_view_destroy(v);
}

/* The first line inside the first item exports its baseline even when
 * the item has wrapped and moves down during cross-axis alignment. */
static void item_baseline(void) {
    const char html[] =
        "<style>body{margin:0;font-size:10px;line-height:10px}"
        "a{display:inline-flex;width:20px;height:30px;align-items:center}"
        ".grid{display:inline-grid;grid-template-columns:12px;grid-template-rows:30px}"
        "span{width:12px}</style>X<a href=a id=a><span>aa bb</span></a>Y";
    sb_view *v = sb_view_create(measure,NULL,NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,60));
    size_t link = find_node(v,"a");
    for (int grid = 0; grid <= 1; ++grid) {
        if (grid) assert(!sb_document_update(v,link,"grid",NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v,100*z) && !sb_view_layout(v,60*z));
            assert(word(v,"aa")->y == 5*z && word(v,"bb")->y == 15*z);
            assert(word(v,"X")->y == 5*z && word(v,"Y")->y == 5*z);
            assert(word(v,"Y")->x == 25*z && sb_view_link_at(v,12*z,29*z) == link);
        }
    }
    sb_view_destroy(v);
}

static void item_sizing(void) {
    const char html[] =
        "<style>body{margin:0;font-size:10px;line-height:10px}"
        "a{display:inline-flex;gap:4px;padding:1px 2px}"
        ".column{flex-direction:column}.raised{z-index:2}</style>"
        "X<a href=a id=link><span id=first>aa</span><span>bbb</span></a>Y";
    sb_view *v = sb_view_create(measure,NULL,NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,80));
    size_t link = find_node(v,"link"), first = find_node(v,"first");
    for (int col = 0; col < 2; ++col) {
        if (col) assert(!sb_document_update(v,link,"column",NULL));
        assert(word(v,"aa")->x == 7 && word(v,"aa")->y == 1);
        assert(word(v,"bbb")->x == (col ? 7 : 21) && word(v,"bbb")->y == (col ? 15 : 1));
        assert(word(v,"Y")->x == (col ? 24 : 38) && word(v,"Y")->y == 1);
    }
    assert(!sb_document_update(v,first,"raised",NULL));
    assert(v->doc.nodes[link].style.display == SB_BLOCK);
    assert(!sb_document_update(v,first,"",NULL));
    assert(v->doc.nodes[link].style.display == SB_INLINE_BLOCK && word(v,"Y")->x == 24);
    sb_view_destroy(v);
}

int main(void) {
    item_sizing();
    item_boxes();
    item_baseline();
    nested();
    middle();
    shifts();
    alignment();
    text_box();
    shrink();
    const char html[] =
        "<style>body{margin:0;background:yellow;line-height:0}"
        "#first{display:var(--box,inline-block);background:red;border:1px solid black;"
        "padding:2px 4px;width:10px;height:10px}.off{--box:none}"
        "#second{display:inline-block;width:20px;margin:0 2px;height:8px}"
        "i{display:inline-block;background:blue;width:24px;max-width:20px;height:8px}</style>"
        "<a id=first href=a></a><a id=second href=b></a><i></i>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,64));
    size_t first = find_node(v,"first");
    for (int state = 0; state < 3; ++state) {
        if (state) assert(!sb_document_update(v,first,state == 1 ? "off" : "",NULL));
        for (int zoom = 1; zoom <= 2; ++zoom) for (int d = 1; d <= 2; ++d) {
            geometry(v,state == 1,64,zoom,d);
            geometry(v,state == 1,44,zoom,d);
        }
    }
    sb_view_destroy(v);
    puts("inline-block text, sizing, wrapping and hit geometry passed");
}
