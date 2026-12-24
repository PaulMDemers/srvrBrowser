#include "core/internal.h"
#include <srvr_browser/site.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    int width = 0;
    for (const char *p = text; *p; ++p) width += *p == ' ' ? size/4 : size/2;
    return (sb_metrics){width,size,0};
}
static void put32(unsigned char *p, uint32_t value) {
    for (int i = 0; i < 4; ++i) p[i] = (unsigned char)(value >> (8*i));
}
/* The site host supplies a 64x32, opaque green, 24-bit BMP. */
static void make_bmp(unsigned char *bmp, size_t length) {
    assert(length == 54 + 64*32*3);
    memset(bmp,0,length);
    bmp[0] = 'B'; bmp[1] = 'M'; put32(bmp+2,(uint32_t)length); put32(bmp+10,54);
    put32(bmp+14,40); put32(bmp+18,64); put32(bmp+22,32); bmp[26] = 1; bmp[28] = 24;
    put32(bmp+34,64*32*3);
    for (size_t i = 54; i < length; i += 3) { bmp[i] = 0x22; bmp[i+1] = 0xaa; bmp[i+2] = 0x11; }
}
static sb_view *load_site(const char *html, int broken, int expected_images) {
    unsigned char bmp[54+64*32*3];
    make_bmp(bmp,sizeof bmp);
    sb_view *view = sb_view_create(measure,NULL,NULL);
    assert(view);
    sb_site *site = sb_site_create(view);
    assert(site && sb_site_open(site,"cards.html",0) == 1);
    int result = 1, images = 0;
    while (result == 1) {
        sb_request request;
        assert(sb_site_next(site,&request));
        if (request.kind == SB_HTML) result = sb_site_complete(site,&request,html,strlen(html));
        else {
            assert(request.kind == SB_BITMAP && !strcmp(request.path,"tile.bmp"));
            ++images;
            result = sb_site_complete(site,&request,broken ? NULL : bmp,broken ? 0 : sizeof bmp);
        }
        assert(result == 0 || result == 1);
    }
    assert(images == expected_images);
    if (broken) assert(strstr(sb_site_message(site),"Image"));
    sb_site_destroy(site);
    return view;
}
static size_t node_id(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (view->doc.nodes[i].id && !strcmp(view->doc.nodes[i].id,id)) return i;
    assert(!"missing node"); return 0;
}
static const sb_command *command(const sb_view *view, const char *id, sb_op op) {
    size_t node = node_id(view,id);
    for (size_t i = 0; i < view->layout.count; ++i)
        if (view->layout.commands[i].node == node && view->layout.commands[i].op == op) return &view->layout.commands[i];
    assert(!"missing command"); return NULL;
}
static void paint_cards(sb_view *view) {
    const uint32_t colors[] = {0xaa0000,0x0000aa,0xaa00aa};
    const char *hrefs[] = {"one","two","three"};
    const int left[] = {0,115,0}, top[] = {0,0,62};
    for (int z = 1; z <= 2; ++z) for (int scale = 1; scale <= 2; ++scale) {
        int width = 220*z, height = 114*z, stride = width*scale+3;
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,width));
        size_t count = (size_t)stride*height*scale;
        uint32_t *pixels = malloc(count*sizeof *pixels);
        assert(pixels);
        for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas,pixels,width,height,stride,scale));
        assert(!sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0));
        for (int y = 0; y < height*scale; ++y) for (int x = 0; x < stride; ++x) {
            int dx = x/scale, dy = y/scale;
            uint32_t expected = x >= width*scale ? 0xaaaaaaaa : 0xffffff;
            const char *target = NULL;
            if (x < width*scale) for (int k = 0; k < 3; ++k)
                if (dx >= left[k]*z && dx < (left[k]+105)*z && dy >= top[k]*z && dy < (top[k]+52)*z) {
                    expected = dx < (left[k]+64)*z && dy < (top[k]+32)*z ? 0x11aa22 : colors[k];
                    target = hrefs[k];
                }
            assert(pixels[(size_t)y*stride+x] == expected);
            if (scale == 1 && x < width) {
                size_t hit = sb_view_link_at(view,x,y);
                if (target) assert(hit && !strcmp(sb_view_link_href(view,hit),target));
                else assert(!hit);
            }
        }
        free(pixels);
    }
}
static void cards(int mode) {
    const int widths[] = {220,70,40,70,70,40,70,70,220,40,40,70,70,200};
    const char *rules[] = {"", "", "", "width:80px", "height:40px", "max-width:40px", "", "", "", "padding-left:3px;padding-right:5px;border:2px solid;margin-left:2px;margin-right:4px",
                           "max-height:20px", "min-height:40px", "min-width:80px", ""};
    const char *attributes[] = {"", "", "", "", "", "", "width=80", "height=40", "", "", "", "", "", ""};
    char html[1500];
    int n = snprintf(html,sizeof html,
        "<style>body{margin:0;background:white}#g{display:flex;gap:10px;flex-wrap:wrap;align-content:start;"
        "font-size:%dpx;line-height:%dpx;background:white}a{display:block;%s}img{display:%s;%s}"
        ".title{font-size:20px;line-height:20px}"
        "#a{background:#aa0000;color:#aa0000}#b{background:#0000aa;color:#0000aa}"
        "#c{background:#aa00aa;color:#aa00aa}</style><div id=g>"
        "<a id=a href=one><img id=ia src=tile.bmp alt=fallback %s><div class=title>00000 00000</div></a>"
        "<a id=b href=two><img id=ib src=tile.bmp alt=fallback %s><div class=title>00000 00000</div></a>"
        "<a id=c href=three><img id=ic src=tile.bmp alt=fallback %s><div class=title>00000 00000</div></a></div>",
        mode == 8 ? 0 : 20, mode == 8 ? 0 : 20, mode == 13 ? "flex:1" : "",
        mode == 8 ? "inline" : "block", rules[mode],
        attributes[mode],attributes[mode],attributes[mode]);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = load_site(html,0,3);
    const char *ids[] = {"a","b","c"}, *images[] = {"ia","ib","ic"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,widths[mode]*z));
        for (int j = 0; j < 3; ++j) {
            const sb_command *box = command(view,ids[j],SB_FILL), *image = command(view,images[j],SB_IMAGE);
            int w = mode == 13 ? (j == 2 ? 200 : 95) : mode == 0 || mode == 8 ? 105 : mode == 1 ? 70 : mode == 2 ? 64 : (mode == 5 || mode == 10) ? 50 : mode == 9 ? 82 : 80;
            int iw = mode <= 2 || mode == 8 || mode == 9 || mode == 13 ? 64 : (mode == 5 || mode == 10) ? 40 : 80, ih = mode <= 2 || mode == 8 || mode == 9 || mode == 13 ? 32 : (mode == 5 || mode == 10) ? 20 : 40;
            int h = mode == 13 ? (j == 2 ? 52 : 72) : mode == 0 || mode == 8 ? 52 : mode <= 2 ? 72 : (mode == 5 || mode == 10) ? 60 : mode == 9 ? 76 : 80;
            int x = mode == 13 && j == 1 ? 105 : (mode == 0 || mode == 8) && j == 1 ? 115 : 0;
            int y = mode == 13 ? (j == 2 ? 82 : 0) : mode == 0 || mode == 8 ? (j == 2 ? 62 : 0) : j*(h+10);
            if (box->x != x*z || box->y != y*z || box->w != w*z || box->h != h*z)
                fprintf(stderr,"image cards mode%d z%d %s %d,%d %dx%d expected %d,%d %dx%d\n",
                        mode,z,ids[j],box->x,box->y,box->w,box->h,x*z,y*z,w*z,h*z);
            assert(box->x == x*z && box->y == y*z && box->w == w*z && box->h == h*z);
            assert(image->x == (x + (mode == 9 ? 7 : 0))*z && image->y == (y + (mode == 9 ? 2 : 0))*z &&
                   image->w == iw*z && image->h == ih*z);
        }
        const int total[] = {114,236,236,260,260,200,260,260,114,248,200,260,260,134};
        assert(command(view,"g",SB_FILL)->h == total[mode]*z);
    }
    if (mode == 0 || mode == 8) paint_cards(view);
    sb_view_destroy(view);
}
static void image_only_cards(void) {
    const char html[] = "<style>body{margin:0}#g{display:flex;gap:10px;flex-wrap:wrap;align-content:start}"
        "a{display:block;background:blue}img{display:block}</style><div id=g>"
        "<a id=a href=one><img id=ia src=tile.bmp></a><a id=b href=two><img id=ib src=tile.bmp></a>"
        "<a id=c href=three><img id=ic src=tile.bmp></a></div>";
    sb_view *view = load_site(html,0,3);
    const char *ids[] = {"a","b","c"};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,140*z));
        for (int j = 0; j < 3; ++j) {
            const sb_command *box = command(view,ids[j],SB_FILL);
            assert(box->x == (j == 1 ? 74 : 0)*z && box->y == (j == 2 ? 42 : 0)*z &&
                   box->w == 64*z && box->h == 32*z);
        }
    }
    sb_view_destroy(view);
}

/* Missing images retain the existing inline alt rendering and fallback. */
static void broken_and_unsupported(void) {
    const char *styles[] = {"img{display:block;width:50%}", "", "", "img{display:block}"};
    for (int mode = 0; mode < 4; ++mode) {
        char html[1400];
        const char *second = mode == 2 ? "<img src=tile.bmp alt=other>" : "";
        int n = snprintf(html,sizeof html,
            "<style>body{margin:0}#g{display:flex;gap:10px;flex-wrap:wrap}a{display:block;background:blue}%s</style>"
            "<div id=g><a id=a href=one><img id=ia src=tile.bmp alt=fallback>%s<div>title</div></a>"
            "<a id=b href=two><img id=ib src=tile.bmp alt=fallback>%s<div>title</div></a>"
            "<a id=c href=three><img id=ic src=tile.bmp alt=fallback>%s<div>title</div></a></div>",
            styles[mode],second,second,second);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = load_site(html,mode == 1 || mode == 3,mode == 2 ? 6 : 3);
        assert(!sb_view_layout(view,220));
        assert(command(view,"a",SB_FILL)->w == 220);
        bool alt = false, image = false;
        for (size_t i = 0; i < view->layout.count; ++i) {
            const sb_command *c = &view->layout.commands[i];
            if (c->op == SB_TEXT && c->text && !strcmp(c->text,"fallback")) alt = true;
            if (c->op == SB_IMAGE) image = true;
        }
        if (mode == 1) assert(alt && !image);
        else if (mode == 3) assert(!image);
        else assert(!alt && image);
        assert(!sb_view_set_zoom(view,200));
        sb_view_destroy(view);
    }
}

static void direct_images(int mode) {
    const char *rules[] = {"", "width:80px;flex-shrink:0", "height:40px;flex-shrink:0"};
    char html[900];
    int len = snprintf(html, sizeof html,
        "<style>body{margin:0;background:white}#g{display:flex;width:140px;gap:10px;"
        "flex-wrap:wrap;align-content:start;align-items:flex-start;background:white}img{%s}</style>"
        "<a id=g href=gallery><img id=ia src=tile.bmp><img id=ib src=tile.bmp>"
        "<img id=ic src=tile.bmp></a>", rules[mode]);
    assert(len > 0 && (size_t)len < sizeof html);
    sb_view *view = load_site(html, 0, 3);
    const char *ids[] = {"ia", "ib", "ic"};
    int iw = mode ? 80 : 64, ih = mode ? 40 : 32;
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,140*z));
        for (int j = 0; j < 3; ++j) {
            const sb_command *image = command(view,ids[j],SB_IMAGE);
            int x = !mode && j == 1 ? 74 : 0;
            int y = mode ? j*50 : j == 2 ? 42 : 0;
            if (image->x != x*z || image->y != y*z || image->w != iw*z || image->h != ih*z)
                fprintf(stderr, "direct mode%d z%d item%d: %d,%d %dx%d expected %d,%d %dx%d\n",
                        mode,z,j,image->x,image->y,image->w,image->h,x*z,y*z,iw*z,ih*z);
            assert(image->x == x*z && image->y == y*z && image->w == iw*z && image->h == ih*z);
        }
        int height = (mode ? 140 : 74)*z;
        for (int scale = 1; scale <= 2; ++scale) {
            int width = 140*z, stride = width*scale+3;
            uint32_t *pixels = malloc((size_t)stride*height*scale*sizeof *pixels);
            assert(pixels);
            for (size_t i = 0; i < (size_t)stride*height*scale; ++i) pixels[i] = 0xaaaaaaaa;
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas,pixels,width,height,stride,scale));
            assert(!sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0));
            for (int y=0; y<height*scale; ++y) for (int x=0; x<stride; ++x) {
                int dx=x/scale, dy=y/scale;
                uint32_t expected=x>=width*scale ? 0xaaaaaaaa : 0xffffff;
                for (int j=0; j<3 && x<width*scale; ++j) {
                    int left=(!mode && j==1 ? 74 : 0)*z;
                    int top=(mode ? j*50 : j==2 ? 42 : 0)*z;
                    if (dx>=left && dx<left+iw*z && dy>=top && dy<top+ih*z) expected=0x11aa22;
                }
                assert(pixels[(size_t)y*stride+x] == expected);
                if (scale==1 && x<width) {
                    size_t hit=sb_view_link_at(view,x,y);
                    assert(hit && !strcmp(sb_view_link_href(view,hit),"gallery"));
                }
            }
            free(pixels);
        }
    }
    sb_view_destroy(view);
}

static void direct_flexing(int mode) {
    const int widths[]={300,90,90,300,90,90,300,90,90,300,90,120,120,300,120,90,300,120,120,300,120,300,240,240,300,300,120,120,120,300,300};
    const int image_widths[]={100,30,64,100,64,30,80,40,30,90,20,64,40,100,40,40,100,64,40,90,40,100,
                              80,80,60,100,60,60,40,100,80};
    const char *rules[]={"flex-grow:1", "min-width:0", "", "flex:1", "flex:1",
                         "flex:1;min-width:0", "flex-grow:1;max-width:80px", "min-width:40px",
                         "overflow:hidden", "flex:1", "min-width:0;max-width:20px",
                         "width:80px", "width:80px;min-width:0", "width:80px;flex-grow:1",
                         "width:40px", "width:40px", "width:80px;flex:1", "width:80px;flex:1",
                         "width:80px;flex:1;min-width:0", "width:80px;flex-grow:1;max-width:90px",
                         "width:80px;overflow:hidden", "width:0;flex-grow:1",
                         "width:50%", "width:50%;min-width:0", "width:20%", "width:20%;flex-grow:1",
                         "width:50%", "width:50%;flex:1", "width:50%;flex:1;min-width:0",
                         "width:0%;flex-grow:1", "width:50%;max-width:80px"};
    int gap=mode==9 ? 15 : 0;
    char html[900];
    int len=snprintf(html,sizeof html,
        "<style>body{margin:0;background:white}#g{display:flex;width:%dpx;gap:%dpx;align-items:flex-start;background:white}"
        "img{%s}</style><a id=g href=gallery><img id=ia src=tile.bmp>"
        "<img id=ib src=tile.bmp><img id=ic src=tile.bmp></a>",widths[mode],gap,rules[mode]);
    assert(len>0 && (size_t)len<sizeof html);
    sb_view *view=load_site(html,0,3);
    const char *ids[]={"ia","ib","ic"};
    int iw=image_widths[mode], ih=iw/2;
    for (int z=1; z<=2; ++z) {
        int width=widths[mode]*z, height=ih*z;
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,width));
        for (int i=0; i<3; ++i) {
            const sb_command *image=command(view,ids[i],SB_IMAGE);
            if (image->x!=i*(iw+gap)*z || image->y!=0 || image->w!=iw*z || image->h!=ih*z)
                fprintf(stderr,"direct flex %d z%d item%d: %d,%d %dx%d expected %d,0 %dx%d\n",
                        mode,z,i,image->x,image->y,image->w,image->h,i*(iw+gap)*z,iw*z,ih*z);
            assert(image->x==i*(iw+gap)*z && image->y==0 && image->w==iw*z && image->h==ih*z);
        }
        for (int scale=1; scale<=2; ++scale) {
            int stride=width*scale+3;
            uint32_t *pixels=malloc((size_t)stride*height*scale*sizeof *pixels);
            assert(pixels);
            for (size_t i=0; i<(size_t)stride*height*scale; ++i) pixels[i]=0xaaaaaaaa;
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas,pixels,width,height,stride,scale));
            assert(!sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0));
            for (int y=0; y<height*scale; ++y) for (int x=0; x<stride; ++x) {
                uint32_t expected=x>=width*scale ? 0xaaaaaaaa : 0xffffff;
                if (x<width*scale) for (int i=0; i<3; ++i)
                    if (x/scale>=i*(iw+gap)*z && x/scale<(i*(iw+gap)+iw)*z) expected=0x11aa22;
                assert(pixels[(size_t)y*stride+x]==expected);
                if (scale==1 && x<width) {
                    size_t hit=sb_view_link_at(view,x,y);
                    assert(hit && !strcmp(sb_view_link_href(view,hit),"gallery"));
                }
            }
            free(pixels);
        }
    }
    sb_view_destroy(view);
}

/* When calc widths are supported by the parser, their distinct negative
 * encodings must stay out of the plain-percentage flex path. */
static void direct_calc_width_fallback(void) {
    const char *html="<style>body{margin:0}#g{display:flex;width:300px;align-items:flex-start}"
        "img{width:calc(50% + 10px)}</style><a id=g href=gallery>"
        "<img id=ia src=tile.bmp><img id=ib src=tile.bmp></a>";
    sb_view *view=load_site(html,0,2);
    assert(view->doc.nodes[node_id(view,"ia")].style.width <= -SB_CALC_BASE);
    {
        assert(!sb_view_layout(view,300));
        const sb_command *a=command(view,"ia",SB_IMAGE), *b=command(view,"ib",SB_IMAGE);
        assert(a->x==0 && a->y==0 && a->w==160 && a->h==80);
        assert(b->x==0 && b->y==80 && b->w==160 && b->h==80);
    }
    sb_view_destroy(view);
}

static void direct_percent_indefinite_fallback(void) {
    const char *html="<style>body{margin:0}#g{display:flex;align-items:flex-start}"
        "img{width:50%}</style><a id=g href=gallery>"
        "<img id=ia src=tile.bmp><img id=ib src=tile.bmp></a>";
    sb_view *view=load_site(html,0,2);
    assert(!sb_view_layout(view,300));
    const sb_command *a=command(view,"ia",SB_IMAGE), *b=command(view,"ib",SB_IMAGE);
    assert(a->x==0 && a->y==0 && a->w==150 && a->h==75);
    assert(b->x==0 && b->y==75 && b->w==150 && b->h==75);
    sb_view_destroy(view);
}

static void direct_percent_fractional_minimum(void) {
    const char *styles[]={"", "min-width:0"};
    for (int mode=0; mode<2; ++mode) {
        char html[600];
        int len=snprintf(html,sizeof html,
            "<style>body{margin:0}#g{display:flex;width:121px;align-items:flex-start}"
            "img{width:50%%;%s}</style><a id=g href=gallery>"
            "<img id=ia src=tile.bmp><img id=ib src=tile.bmp></a>",styles[mode]);
        assert(len>0 && (size_t)len<sizeof html);
        sb_view *view=load_site(html,0,2);
        assert(!sb_view_layout(view,121));
        const sb_command *a=command(view,"ia",SB_IMAGE), *b=command(view,"ib",SB_IMAGE);
        if (!mode) {
            assert(a->x==0 && a->y==0 && a->w==61 && b->x==0 && b->y==a->h);
        } else {
            assert(a->x==0 && a->w==61 && b->x==61 && b->w==60 && b->y==0);
        }
        assert(!sb_view_set_zoom(view,200) && !sb_view_layout(view,242));
        a=command(view,"ia",SB_IMAGE); b=command(view,"ib",SB_IMAGE);
        assert(a->x==0 && a->w==121 && b->x==121 && b->w==121 && b->y==0);
        sb_view_destroy(view);
    }
}

static void direct_percent_rounding(void) {
    const char *html="<style>body{margin:0}#g{display:flex;width:241px;align-items:flex-start}"
        "img{width:50%}</style><a id=g href=gallery>"
        "<img id=ia src=tile.bmp><img id=ib src=tile.bmp></a>";
    sb_view *view=load_site(html,0,2);
    for (int z=1; z<=2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,241*z));
        const sb_command *a=command(view,"ia",SB_IMAGE), *b=command(view,"ib",SB_IMAGE);
        int first=z==1 ? 121 : 241, second=241*z-first;
        assert(a->x==0 && a->w==first && a->h==(first+1)/2);
        assert(b->x==first && b->w==second && b->h==(second+1)/2);
    }
    sb_view_destroy(view);
}

static void direct_definite_stretch(int mode) {
    const int widths[]={300,300,300,300,600,600,300,300,300,300,300,300,300,300};
    const int image_widths[]={160,100,160,100,200,190,120,100,100,200,80,100,150,100};
    const char *rules[]={"", "min-width:0", "flex:1", "flex:1;min-width:0", "flex-grow:1", "flex:1",
                         "max-width:120px", "min-width:40px", "overflow:hidden", "width:200px;flex-shrink:0",
                         "width:80px", "width:80px;flex:1;min-width:0", "width:50%", "width:50%;min-width:0"};
    int gap=mode==5 ? 15 : 0;
    char html[900];
    int len=snprintf(html,sizeof html,
        "<style>body{margin:0;background:white}#g{display:flex;width:%dpx;height:80px;gap:%dpx;background:white}"
        "img{%s}</style><a id=g href=gallery><img id=ia src=tile.bmp>"
        "<img id=ib src=tile.bmp><img id=ic src=tile.bmp></a>",widths[mode],gap,rules[mode]);
    assert(len>0 && (size_t)len<sizeof html);
    const char *ids[]={"ia","ib","ic"};
    sb_view *view=load_site(html,0,3);
    int iw=image_widths[mode];
    for (int z=1; z<=2; ++z) {
        int width=widths[mode]*z, height=80*z;
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,width));
        for (int i=0; i<3; ++i) {
            const sb_command *image=command(view,ids[i],SB_IMAGE);
            if (image->x!=i*(iw+gap)*z || image->y!=0 || image->w!=iw*z || image->h!=height)
                fprintf(stderr,"definite stretch %d z%d item%d: %d,%d %dx%d expected %d,0 %dx%d\n",
                        mode,z,i,image->x,image->y,image->w,image->h,i*(iw+gap)*z,iw*z,height);
            assert(image->x==i*(iw+gap)*z && image->y==0 && image->w==iw*z && image->h==height);
        }
        for (int scale=1; scale<=2; ++scale) {
            int stride=width*scale+3;
            uint32_t *pixels=malloc((size_t)stride*height*scale*sizeof *pixels);
            assert(pixels);
            for (size_t i=0; i<(size_t)stride*height*scale; ++i) pixels[i]=0xaaaaaaaa;
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas,pixels,width,height,stride,scale));
            assert(!sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0));
            for (int y=0; y<height*scale; ++y) for (int x=0; x<stride; ++x) {
                uint32_t expected=x>=width*scale ? 0xaaaaaaaa : 0xffffff;
                if (x<width*scale) for (int i=0; i<3; ++i)
                    if (x/scale>=i*(iw+gap)*z && x/scale<(i*(iw+gap)+iw)*z) expected=0x11aa22;
                assert(pixels[(size_t)y*stride+x]==expected);
                if (scale==1 && x<width) {
                    size_t hit=sb_view_link_at(view,x,y);
                    assert(hit && !strcmp(sb_view_link_href(view,hit),"gallery"));
                }
            }
            free(pixels);
        }
    }
    sb_view_destroy(view);
}
static void direct_definite_center(int mode) {
    char html[700];
    int len=snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:flex;width:300px;height:80px}img{align-self:center;%s}</style>"
        "<a id=g href=gallery><img id=ia src=tile.bmp><img id=ib src=tile.bmp>"
        "<img id=ic src=tile.bmp></a>",mode ? "flex:1;min-width:0" : "");
    assert(len>0 && (size_t)len<sizeof html);
    const char *ids[]={"ia","ib","ic"};
    sb_view *view=load_site(html,0,3);
    int iw=mode ? 100 : 64, ih=iw/2, y=(80-ih)/2;
    for (int z=1; z<=2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,300*z));
        for (int i=0; i<3; ++i) {
            const sb_command *image=command(view,ids[i],SB_IMAGE);
            assert(image->x==i*iw*z && image->y==y*z && image->w==iw*z && image->h==ih*z);
        }
    }
    sb_view_destroy(view);
}

static void direct_definite_edges(void) {
    const char *html="<style>body{margin:0}#g{display:flex;width:300px;height:80px}"
        "img{padding:5px;border:2px solid;margin:3px}</style>"
        "<a id=g href=gallery><img id=ia src=tile.bmp><img id=ib src=tile.bmp>"
        "<img id=ic src=tile.bmp></a>";
    const char *ids[]={"ia","ib","ic"};
    sb_view *view=load_site(html,0,3);
    for (int z=1; z<=2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,300*z));
        for (int i=0; i<3; ++i) {
            const sb_command *image=command(view,ids[i],SB_IMAGE);
            assert(image->x==(10+140*i)*z && image->y==10*z && image->w==120*z && image->h==60*z);
        }
    }
    sb_view_destroy(view);
}

static void direct_flex_edges(int mode) {
    char html[700];
    int len=snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:flex;width:300px;align-items:flex-start}"
        "img{%s;min-width:0;padding:5px;border:2px solid;margin:3px}</style>"
        "<a id=g href=gallery><img id=ia src=tile.bmp><img id=ib src=tile.bmp>"
        "<img id=ic src=tile.bmp></a>",mode==2 ? "width:50%;box-sizing:border-box" :
        mode==1 ? "width:100px;box-sizing:border-box" : "flex:1");
    assert(len>0 && (size_t)len<sizeof html);
    const char *ids[]={"ia","ib","ic"};
    sb_view *view=load_site(html,0,3);
    for (int z=1; z<=2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,300*z));
        for (int i=0; i<3; ++i) {
            const sb_command *image=command(view,ids[i],SB_IMAGE);
            assert(image->x==(10+100*i)*z && image->y==10*z && image->w==80*z && image->h==40*z);
        }
    }
    sb_view_destroy(view);
}

static void direct_stretch(int mode) {
    const char *rules[]={"", "#g{height:80px}img{width:64px;flex-shrink:0}",
                         "img{min-height:40px;flex-shrink:0}", "img{flex:1;min-width:0}"};
    char html[900];
    int len=snprintf(html,sizeof html,
        "<style>body{margin:0;background:white}#g{display:flex;width:300px;background:white}"
        "#box{width:20px;height:80px;flex-shrink:0;background:red}%s</style>"
        "<a id=g href=gallery><img id=ia src=tile.bmp><div id=box></div>"
        "<img id=ib src=tile.bmp></a>",rules[mode]);
    assert(len>0 && (size_t)len<sizeof html);
    sb_view *view=load_site(html,0,2);
    int image_width=mode==2 ? 80 : mode==3 ? 140 : 64;
    for (int z=1; z<=2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,300*z));
        const sb_command *a=command(view,"ia",SB_IMAGE), *b=command(view,"ib",SB_IMAGE);
        const sb_command *box=command(view,"box",SB_FILL);
        assert(a->x==0 && a->y==0 && a->w==image_width*z && a->h==80*z);
        assert(box->x==image_width*z && box->y==0 && box->w==20*z && box->h==80*z);
        assert(b->x==(image_width+20)*z && b->y==0 && b->w==image_width*z && b->h==80*z);
        for (int scale=1; scale<=2; ++scale) {
            int width=300*z, height=80*z, stride=width*scale+3;
            uint32_t *pixels=malloc((size_t)stride*height*scale*sizeof *pixels);
            assert(pixels);
            for (size_t i=0; i<(size_t)stride*height*scale; ++i) pixels[i]=0xaaaaaaaa;
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas,pixels,width,height,stride,scale));
            assert(!sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0));
            for (int y=0; y<height*scale; ++y) for (int x=0; x<stride; ++x) {
                int dx=x/scale;
                uint32_t expected=x>=width*scale ? 0xaaaaaaaa :
                    dx<image_width*z || (dx>=(image_width+20)*z && dx<(2*image_width+20)*z) ? 0x11aa22 :
                    dx<(image_width+20)*z ? 0xff0000 : 0xffffff;
                assert(pixels[(size_t)y*stride+x]==expected);
                if (scale==1 && x<width) {
                    size_t hit=sb_view_link_at(view,x,y);
                    assert(hit && !strcmp(sb_view_link_href(view,hit),"gallery"));
                }
            }
            free(pixels);
        }
    }
    sb_view_destroy(view);
}

static void direct_stretch_edges(void) {
    const char *html="<style>body{margin:0}#g{display:flex;width:300px}"
        "img{padding:5px;border:2px solid;margin:3px;flex-shrink:0}"
        "#box{width:20px;height:80px;flex-shrink:0;background:red}</style>"
        "<a id=g href=gallery><img id=ia src=tile.bmp><div id=box></div>"
        "<img id=ib src=tile.bmp></a>";
    sb_view *view=load_site(html,0,2);
    for (int z=1; z<=2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,300*z));
        const sb_command *a=command(view,"ia",SB_IMAGE), *b=command(view,"ib",SB_IMAGE);
        const sb_command *box=command(view,"box",SB_FILL);
        assert(a->x==10*z && a->y==10*z && a->w==64*z && a->h==60*z);
        assert(box->x==84*z && box->y==0 && box->w==20*z && box->h==80*z);
        assert(b->x==114*z && b->y==10*z && b->w==64*z && b->h==60*z);
    }
    sb_view_destroy(view);
}

static void direct_automatic_minimum(void) {
    const char *html="<style>body{margin:0}#g{display:flex;width:40px;gap:10px;"
        "align-items:flex-start}</style><a id=g href=gallery>"
        "<img id=ia src=tile.bmp><img id=ib src=tile.bmp><img id=ic src=tile.bmp></a>";
    sb_view *view=load_site(html,0,3);
    const char *ids[]={"ia","ib","ic"};
    for (int z=1; z<=2; ++z) {
        assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,200*z));
        for (int i=0; i<3; ++i) {
            const sb_command *image=command(view,ids[i],SB_IMAGE);
            assert(image->x==i*74*z && image->y==0 && image->w==64*z && image->h==32*z);
        }
    }
    sb_view_destroy(view);
}

static void direct_mixed_and_fallback(void) {
    const char *styles[] = {
        "#g{align-items:center;width:200px}div{width:20px;height:50px;background:red}",
        "#g{align-items:flex-start}img{flex-grow:1;width:50%;height:40px}",
        "#g{align-items:flex-start}img{width:80px;height:40px}",
        "#g{align-items:flex-start}img{width:50%;min-width:10%;flex-shrink:0}",
        "#g{height:80px;align-items:stretch}",
        "img{max-height:50px;flex-shrink:0}"
    };
    for (int mode=0; mode<6; ++mode) {
        char html[900];
        int len=snprintf(html,sizeof html,
            "<style>body{margin:0}#g{display:flex;width:140px;gap:10px;flex-wrap:wrap}%s</style>"
            "<a id=g href=gallery><img id=ia src=tile.bmp>%s<img id=ib src=tile.bmp></a>",
            styles[mode],mode==0 ? "<div id=box></div>" : "");
        assert(len>0 && (size_t)len<sizeof html);
        sb_view *view=load_site(html,0,2);
        for (int z=1; z<=2; ++z) {
            assert(!sb_view_set_zoom(view,z*100) && !sb_view_layout(view,200*z));
            const sb_command *a=command(view,"ia",SB_IMAGE), *b=command(view,"ib",SB_IMAGE);
            if (!mode) {
                const sb_command *box=command(view,"box",SB_FILL);
                assert(a->x==0 && a->y==9*z && a->w==64*z && a->h==32*z);
                assert(box->x==74*z && box->y==0 && box->w==20*z && box->h==50*z);
                assert(b->x==104*z && b->y==9*z && b->w==64*z && b->h==32*z);
            } else {
                /* Each unsupported combination retains the existing block fallback. */
                assert(a->x==0 && a->y==0 && b->x==0 && b->y==a->h);
            }
        }
        sb_view_destroy(view);
    }
    const char *broken="<style>body{margin:0}#g{display:flex;align-items:flex-start}</style>"
        "<a id=g href=gallery><img src=tile.bmp alt=fallback></a>";
    sb_view *view=load_site(broken,1,1);
    assert(!sb_view_layout(view,200));
    bool alt=false, image=false;
    for (size_t i=0; i<view->layout.count; ++i) {
        const sb_command *c=&view->layout.commands[i];
        if (c->op==SB_TEXT && c->text && !strcmp(c->text,"fallback")) alt=true;
        if (c->op==SB_IMAGE) image=true;
    }
    assert(alt && !image);
    sb_view_destroy(view);
}

static void image_ratios(void) {
    const char html[] =
        "<style>body{margin:0}img{display:block;aspect-ratio:1}.natural{aspect-ratio:auto 1}"
        ".row{display:flex;width:300px;height:80px}.grow{display:flex;align-items:start;width:200px}"
        ".grow img{flex:1;min-width:0}#w{display:inline-block;width:100px}#h{height:80px}"
        "#edge{box-sizing:border-box;width:100px;padding:4px 2px;aspect-ratio:2/1}"
        "#fixed{width:90px;height:30px}</style>"
        "<img id=both src=tile.bmp><img id=w src=tile.bmp><img id=h src=tile.bmp>"
        "<img id=edge src=tile.bmp><img id=fixed src=tile.bmp>"
        "<a class=row href=stretch><img id=s src=tile.bmp><img id=n class=natural src=tile.bmp></a>"
        "<a class=grow href=expand><img id=g src=tile.bmp><img id=t class=natural src=tile.bmp></a>";
    sb_view *view = load_site(html,0,9);
    const char *ids[] = {"both","w","h","edge","fixed","s","n","g","t"};
    int widths[] = {64,100,80,96,90,80,160,100,100};
    int heights[] = {64,100,80,42,30,80,80,100,50};
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view,100*z) && !sb_view_layout(view,320*z));
        for (int i = 0; i < 9; ++i) {
            const sb_command *c = command(view,ids[i],SB_IMAGE);
            if (c->w != widths[i]*z || c->h != heights[i]*z)
                fprintf(stderr,"%s %dx%d, expected %dx%d\n",ids[i],c->w,c->h,widths[i]*z,heights[i]*z);
            assert(c->w == widths[i]*z && c->h == heights[i]*z);
            if (i >= 5) {
                size_t link = sb_view_link_at(view,c->x+c->w-1,c->y+c->h-1);
                assert(link && !strcmp(sb_view_link_href(view,link),i <= 6 ? "stretch" : "expand"));
            }
        }
    }
    sb_view_destroy(view);
}

int main(void) {
    direct_calc_width_fallback();
    direct_percent_fractional_minimum();
    direct_percent_indefinite_fallback();
    direct_percent_rounding();
    image_ratios();
    direct_definite_center(0);
    direct_definite_center(1);
    direct_definite_edges();
    for (int mode=0; mode<14; ++mode) direct_definite_stretch(mode);
    for (int mode=0; mode<31; ++mode) direct_flexing(mode);
    direct_flex_edges(0);
    direct_flex_edges(1);
    direct_flex_edges(2);
    direct_stretch_edges();
    for (int mode=0; mode<4; ++mode) direct_stretch(mode);
    direct_automatic_minimum();
    direct_mixed_and_fallback();
    for (int mode = 0; mode < 3; ++mode) direct_images(mode);
    broken_and_unsupported();
    image_only_cards();
    for (int mode = 0; mode < 14; ++mode) cards(mode);
    puts("site-loaded image flex cards passed");
    return 0;
}
