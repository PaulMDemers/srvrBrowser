#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t node(sb_view *v, const char *id) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing element");
    return 0;
}
static void dimensions(sb_view *v, const char *id, int w, int h, int zoom) {
    size_t target = node(v,id);
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op != SB_FILL || c->node != target) continue;
        if (c->w != w*zoom || c->h != h*zoom)
            fprintf(stderr,"%s: got %d x %d, expected %d x %d\n",id,c->w,c->h,w*zoom,h*zoom);
        assert(c->w == w*zoom && c->h == h*zoom);
        return;
    }
    assert(!"missing fill");
}
static void sizing(void) {
    const char page[] =
        "<style>body{margin:0}div{width:60px;aspect-ratio:1.5;background:red}"
        "#border,#auto{border:2px solid black;padding:2px;box-sizing:border-box;aspect-ratio:2}"
        "#auto{aspect-ratio:2 auto}#rev{height:20px;width:auto;aspect-ratio:auto 5/2}"
        "#both{height:10px}#cap{max-width:30px}#min{min-height:48px}"
        "#max{max-height:20px}#big,#clip,#zero{aspect-ratio:6/1}"
        "i{display:block;height:24px}#clip{overflow:hidden}#zero{min-height:0}"
        "#bad{aspect-ratio:0/1;aspect-ratio:1/0;aspect-ratio:2/;aspect-ratio:-3}"
        "#badvar{aspect-ratio:var(--absent)}#parent{aspect-ratio:3/1}"
        "#child{width:30px;aspect-ratio:inherit}"
        "#decimal{aspect-ratio:1.25 / .5;aspect-ratio:1 / 2 / 3;aspect-ratio:2auto}"
        "#reset{aspect-ratio:unset}#initial{aspect-ratio:initial}</style>"
        "<div id=border></div><div id=auto></div><div id=rev></div><div id=both></div>"
        "<div id=cap></div><div id=min></div><div id=max></div><div id=big><i></i></div>"
        "<div id=clip><i></i></div><div id=zero><i></i></div><div id=bad></div>"
        "<div id=badvar></div><div id=parent><div id=child></div></div><div id=decimal></div>"
        "<div id=reset></div><div id=initial></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v,page,strlen(page)));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v,100*z) && !sb_view_layout(v,80*z));
        dimensions(v,"border",60,30,z);
        dimensions(v,"auto",60,34,z);
        dimensions(v,"rev",50,20,z);
        dimensions(v,"both",60,10,z);
        dimensions(v,"cap",30,20,z);
        dimensions(v,"min",60,48,z);
        dimensions(v,"max",60,20,z);
        dimensions(v,"big",60,24,z);
        dimensions(v,"clip",60,10,z);
        dimensions(v,"zero",60,10,z);
        dimensions(v,"parent",60,20,z);
        dimensions(v,"child",30,10,z);
        dimensions(v,"decimal",60,24,z);
        assert(!v->doc.nodes[node(v,"reset")].style.ratio_width);
        assert(!v->doc.nodes[node(v,"initial")].style.ratio_width);
        assert(!v->doc.nodes[node(v,"bad")].style.ratio_width);
        assert(!v->doc.nodes[node(v,"badvar")].style.ratio_width);
    }
    sb_view_destroy(v);
}

static void containers(void) {
    const char page[] =
        "<style>body{margin:0;line-height:0}a{display:block;background:red;aspect-ratio:2;width:32px}"
        "#grid{display:grid;grid-template-columns:40px 40px;grid-auto-rows:32px}"
        "#flex{display:flex;align-items:start}#flex a{flex:1 0 40px;aspect-ratio:5/4}"
        ".stretch{align-self:stretch}.all{align-items:stretch}#normal{align-self:normal}"
        "#ib{display:inline-block;vertical-align:top}i{display:block;height:24px}</style>"
        "<div id=grid><a id=normal></a><a id=stretch class=stretch></a><a id=default></a></div>"
        "<div id=flex><a id=item></a><a></a></div><a id=ib><i></i></a>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v,page,strlen(page)) && !sb_view_layout(v,80));
    for (int k = 0; k < 3; ++k) {
        if (k) assert(!sb_document_update(v,node(v,"grid"),k == 1 ? "all" : "",NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v,100*z) && !sb_view_layout(v,80*z));
            dimensions(v,"normal",32,16,z);
            dimensions(v,"stretch",32,32,z);
            dimensions(v,"default",32,k == 1 ? 32 : 16,z);
            dimensions(v,"item",40,32,z);
            dimensions(v,"ib",32,24,z);
        }
    }
    sb_view_destroy(v);
}

static void paint(void) {
    const char page[] =
        "<style>body{margin:0;background:yellow}a{display:block;width:80%;aspect-ratio:var(--r,2);"
        "background:red}i{display:block;height:50%;background:blue}.wide{--r:4 / 1}</style>"
        "<a id=a href=go><i></i></a>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v,page,strlen(page)) && !sb_view_layout(v,80));
    size_t link = node(v,"a");
    for (int state = 0; state < 3; ++state) {
        if (state) assert(!sb_document_update(v,link,state == 1 ? "wide" : "",NULL));
        int height = state == 1 ? 16 : 32;
        for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
            int scale = z*d, stride = 80*scale+1;
            uint32_t pixels[321*160] = {0};
            struct desk_canvas canvas;
            assert(!sb_view_set_zoom(v,100*z) && !sb_view_layout(v,80*z));
            assert(!desk_canvas_init_scaled(&canvas,pixels,80*z,40*z,stride,d));
            assert(!sb_srvrui_paint(v,&canvas,(struct desk_rect){0,0,80*z,40*z},0));
            for (int y = 0; y < 40*scale; ++y) for (int x = 0; x < 80*scale; ++x) {
                int hit = x < 64*scale && y < height*scale;
                uint32_t expected = !hit ? 0xffff00 : y < height*scale/2 ? 0x0000ff : 0xff0000;
                assert(pixels[y*stride+x] == expected);
                assert(sb_view_link_at(v,x/d,y/d) == (hit ? link : 0));
            }
        }
    }
    sb_view_destroy(v);
}
static void intrinsic(void) {
    const char page[] =
        "<style>body{margin:0}div{background:green}i{display:block}"
        "#empty{width:min-content;max-height:100px}#empty i{height:100%;aspect-ratio:1}"
        "#min{width:min-content;aspect-ratio:4;height:300px;max-height:25px}"
        "#cap{aspect-ratio:1;max-height:100px;width:max-content}#cap i{width:200px}"
        "#floor{aspect-ratio:1;float:left;min-height:100px;height:100%}"
        "#child{aspect-ratio:1/2;height:100px}#child i{width:100px}</style>"
        "<div id=empty><i></i></div><div id=min></div><div id=cap><i></i></div>"
        "<div id=child><i></i></div><div id=floor></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v,page,strlen(page)));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v,100*z) && !sb_view_layout(v,320*z));
        dimensions(v,"empty",0,0,z);
        dimensions(v,"min",100,25,z);
        dimensions(v,"cap",100,100,z);
        dimensions(v,"child",100,100,z);
        dimensions(v,"floor",100,100,z);
    }
    sb_view_destroy(v);
}

static void flexible(void) {
    const char html[] =
        "<style>body{margin:0;background:yellow}.row{display:flex;gap:4px;height:16px}"
        "a{background:green;aspect-ratio:2;min-width:0}.content a{width:10px;flex-basis:var(--size,content);"
        "aspect-ratio:5/2;height:16px}#other{background:blue}</style>"
        "<div class=row id=row><a id=link href=one></a><a id=other href=two></a></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,80));
    size_t row = node(v,"row"), first = node(v,"link"), second = node(v,"other");
    for (int state = 0; state < 3; ++state) {
        if (state) assert(!sb_document_update(v,row,state == 1 ? "row content" : "row",NULL));
        int width = state == 1 ? 38 : 32;
        for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
            int scale = z*d, stride = 80*scale;
            uint32_t pixels[320*80] = {0};
            struct desk_canvas canvas;
            assert(!sb_view_set_zoom(v,100*z) && !sb_view_layout(v,80*z));
            dimensions(v,"link",width,16,z);
            dimensions(v,"other",width,16,z);
            assert(!desk_canvas_init_scaled(&canvas,pixels,80*z,20*z,stride,d));
            assert(!sb_srvrui_paint(v,&canvas,(struct desk_rect){0,0,80*z,20*z},0));
            for (int y = 0; y < 20*scale; ++y) for (int x = 0; x < stride; ++x) {
                int col = x/scale;
                size_t hit = y >= 16*scale ? 0 : col < width ? first :
                             col >= width+4 && col < width*2+4 ? second : 0;
                assert(sb_view_link_at(v,x/d,y/d) == hit);
                assert(pixels[y*stride+x] == (hit == first ? 0x008000 : hit == second ? 0x0000ff : 0xffff00));
            }
        }
    }
    sb_view_destroy(v);
}

/* Logical and physical sizes share a cascade slot in horizontal flow. */
static void logical_sizes(void) {
    const char html[] =
        "<style>body{margin:0}div{background:green}"
        "#a{width:60px;inline-size:50%;block-size:40px;height:30px}"
        "#b{inline-size:100%;max-inline-size:90px;block-size:10px;min-block-size:22px}"
        "#c{inline-size:40px;min-inline-size:74px;aspect-ratio:2;max-block-size:28px}"
        "#d{width:24px!important;inline-size:44px;block-size:var(--h,12px)}"
        "#e{inline-size:calc(50% - 4px);aspect-ratio:2}</style>"
        "<div id=a></div><div id=b></div><div id=c></div><div id=d></div><div id=e></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v,100*z) && !sb_view_layout(v,200*z));
        dimensions(v,"a",100,30,z);
        dimensions(v,"b",90,22,z);
        dimensions(v,"c",74,28,z);
        dimensions(v,"d",24,12,z);
        dimensions(v,"e",96,48,z);
    }
    sb_view_destroy(v);
}

int main(void) {
    logical_sizes();
    flexible();
    intrinsic();
    sizing();
    containers();
    paint();
    puts("aspect ratio layout and reflow passed");
}
