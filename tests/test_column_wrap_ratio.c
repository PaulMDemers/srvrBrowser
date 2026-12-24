#include <srvr_browser/srvrui.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Wrapped column flex growth should transfer the final 100px main size
 * through the child's 1:1 ratio. The inline flex container remains 50px
 * wide; the green child paints beyond it. The basis and start-aligned
 * variants cover the adjacent intrinsic sizing paths, and the nested
 * percentage block must be laid out against the final child width. */
static int run_case(const char *name, const char *parent_rule, const char *child_rule,
                    int expected_width, int zoom, int density, int nested) {
    char html[1000];
    int n=snprintf(html,sizeof html,
        "<!doctype html><style>body{margin:0;font-size:0;background:white}"
        "#outer{display:inline-flex;flex-direction:column;height:100px;background:red;%s}"
        "#inner{background:green;aspect-ratio:1/1;min-height:0;height:50px;flex:1;%s}"
        "#child{width:100%%;height:10px;background:blue}"
        "</style><div id=outer><div id=inner>%s</div></div>",
        parent_rule,child_rule,nested ? "<div id=child></div>" : "");
    if (n<0 || (size_t)n>=sizeof html) return 1;
    sb_view *view=sb_srvrui_create(NULL);
    if (!view || sb_view_load_html(view,html,(size_t)n) ||
        sb_view_set_zoom(view,100*zoom) || sb_view_layout(view,150*zoom)) {
        fprintf(stderr,"%s: view setup failed\n",name);
        if (view) sb_view_destroy(view);
        return 1;
    }
    int width=150*zoom, height=110*zoom, stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);
    if (!pixels) { sb_view_destroy(view); return 1; }
    for (size_t i=0; i<count; ++i) pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if (desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
        sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)) {
        fprintf(stderr,"%s: paint failed\n",name);
        free(pixels); sb_view_destroy(view); return 1;
    }
    size_t differences=0;
    int first_x=-1, first_y=-1;
    uint32_t first_got=0, first_expected=0;
    for (int y=0; y<height*density; ++y) for (int x=0; x<stride; ++x) {
        int dx=x/density/zoom, dy=y/density/zoom;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa :
                          (dx<expected_width && dy<100 ?
                           (nested && dy<10 ? 0x0000ff : 0x008000) : 0xffffff);
        uint32_t got=pixels[(size_t)y*stride+x];
        if (got!=expected) {
            if (!differences) { first_x=x; first_y=y; first_got=got; first_expected=expected; }
            ++differences;
        }
    }
    printf("%s zoom=%d density=%d %s mismatched=%zu",name,zoom,density,
           differences ? "FAIL" : "PASS",differences);
    if (differences) printf(" first=(%d,%d) got=%06x expected=%06x",first_x,first_y,
                            (unsigned)first_got,(unsigned)first_expected);
    putchar('\n');
    free(pixels); sb_view_destroy(view);
    return differences != 0;
}
/* A linked descendant must be indexed from the final command range. A
 * relative layer is re-emitted; an absolute descendant takes the fallback. */
static int run_link_case(int layered, int zoom, int density) {
    char html[1000];
    int n=snprintf(html,sizeof html,
        "<style>body{margin:0;background:white}#outer{display:flex;flex-direction:column;"
        "flex-wrap:wrap;width:%dpx;height:100px}#inner{display:block;background:green;"
        "aspect-ratio:1/1;min-height:0;height:50px;flex:1;%s}"
        "#child{width:%s;height:10px;background:blue;%s}</style>"
        "<div id=outer><a id=inner href=target><div id=child></div></a></div>",
        layered==2 ? 100 : 50,
        layered==1 ? "position:relative;left:10px;z-index:1" : layered==2 ? "position:relative;z-index:1" : "",
        layered==2 ? "100px" : "100%", layered==2 ? "position:absolute;left:0;top:0" : "");
    if (n<0 || (size_t)n>=sizeof html) return 1;
    sb_view *view=sb_srvrui_create(NULL);
    if (!view || sb_view_load_html(view,html,(size_t)n) ||
        sb_view_set_zoom(view,100*zoom) || sb_view_layout(view,150*zoom)) {
        if (view) sb_view_destroy(view);
        return 1;
    }
    int width=150*zoom, height=110*zoom, stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);
    if (!pixels) { sb_view_destroy(view); return 1; }
    for (size_t i=0;i<count;++i) pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if (desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
        sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)) {
        free(pixels); sb_view_destroy(view); return 1;
    }
    size_t errors=0;
    int shift=layered==1 ? 10 : 0;
    for (int y=0;y<height*density;++y) for (int x=0;x<stride;++x) {
        int dx=x/density/zoom, dy=y/density/zoom;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa :
            dx>=shift && dx<shift+100 && dy<100 ? (dy<10 ? 0x0000ff : 0x008000) : 0xffffff;
        if (pixels[(size_t)y*stride+x]!=expected) ++errors;
        if (density==1 && x<width) {
            size_t hit=sb_view_link_at(view,x,y);
            int linked=dx>=shift && dx<shift+100 && dy<100;
            if (linked ? (!hit || strcmp(sb_view_link_href(view,hit),"target")) : hit!=0) ++errors;
        }
    }
    printf("%s zoom=%d density=%d %s errors=%zu\n",
           layered==2 ? "absolute-fallback" : layered ? "relaid-layer" : "relaid-link",
           zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels); sb_view_destroy(view); return errors != 0;
}

/* A positioned ratio item paints above a later overlapping sibling and
 * its hit region follows the final, relatively shifted command range. */
static int run_overlap_case(int zoom, int density) {
    const char *html="<style>body{margin:0;background:white}#outer{display:flex;"
        "flex-direction:column;flex-wrap:wrap;width:50px;height:100px}a{display:block;"
        "aspect-ratio:1;min-height:0;height:50px;flex:1}#a{position:relative;top:40px;"
        "z-index:2;background:red}#b{background:blue}</style>"
        "<div id=outer><a id=a href=one></a><a id=b href=two></a></div>";
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) ||
       sb_view_set_zoom(view,zoom*100) || sb_view_layout(view,80*zoom)){
        if(view)sb_view_destroy(view);return 1;
    }
    int width=80*zoom,height=100*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        const char *target=dx<50 && dy>=40 && dy<90 ? "one" :
                           dx<50 && dy>=90 ? "two" : NULL;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : !target ? 0xffffff :
                          !strcmp(target,"one") ? 0xff0000 : 0x0000ff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(target ? (!hit || strcmp(sb_view_link_href(view,hit),target)) : hit!=0)errors++;
        }
    }
    printf("relaid-overlap zoom=%d density=%d %s errors=%zu\n",zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

/* Re-emission must retain flex order and link indexing across two lines. */
static int run_order_case(int zoom, int density) {
    const char *html="<style>body{margin:0;background:white;font-size:10px}#outer{display:flex;"
        "flex-direction:column;flex-wrap:wrap;width:150px;height:100px;gap:10px;"
        "align-content:flex-start}a{display:block;aspect-ratio:1;min-height:0;"
        "height:60px;flex:0 0 auto}#a{order:2;background:red;color:red}#b{order:1;background:blue;color:blue}</style>"
        "<div id=outer><a id=a href=one>A</a><a id=b href=two>B</a></div>";
    sb_view *view=sb_srvrui_create(NULL);
    if (!view || sb_view_load_html(view,html,strlen(html)) ||
        sb_view_set_zoom(view,zoom*100) || sb_view_layout(view,150*zoom)) {
        if(view)sb_view_destroy(view);return 1;
    }
    int width=150*zoom,height=110*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels); if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        const char *target=dy<60 && dx<60 ? "two" : dy<60 && dx>=70 && dx<130 ? "one" : NULL;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : !target ? 0xffffff :
                          !strcmp(target,"two") ? 0x0000ff : 0xff0000;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(target ? (!hit || strcmp(sb_view_link_href(view,hit),target)) : hit!=0)errors++;
        }
    }
    if(strcmp(sb_view_text(view),"A\nB"))errors++;
    printf("relaid-order zoom=%d density=%d %s errors=%zu\n",zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

/* The inline container contributes the sum of the unflexed widths of its
 * wrapped lines. Its final item widths may overflow that intrinsic box. */
static int run_intrinsic_columns(int mode, int zoom, int density) {
    const char *parent[]={"flex-wrap:wrap", "flex-wrap:wrap", "flex-wrap:nowrap", "flex-wrap:wrap", "flex-wrap:wrap",
                          "flex-wrap:wrap;width:min-content", "flex-wrap:wrap;width:max-content",
                          "flex-wrap:wrap;gap:0px", "flex-wrap:wrap",
                          "flex-wrap:wrap;height:65px;box-sizing:border-box"};
    const char *child[]={"height:50px;flex:1 1 40px", "height:40px;flex:1 1 40px",
                         "height:50px;flex:1 1 40px", "height:50px;flex:1 1 20px",
                         "height:50px;flex:1 1 40px;max-width:30px", "height:50px;flex:1 1 40px",
                         "height:50px;flex:1 1 40px", "height:50px;flex:1 1 40px", "height:51px;flex:1 1 40px",
                         "height:50px;flex:1 1 40px"};
    const int widths[]={110,140,50,50,70,50,110,100,112,110}, counts[]={2,3,2,2,2,2,2,2,2,2};
    char html[1400];
    int n=snprintf(html,sizeof html,
        "<style>body{margin:0;font-size:0;background:white}#outer{display:inline-flex;"
        "flex-direction:column;height:60px;gap:10px;padding-bottom:5px;background:red;%s}"
        "a{display:block;background:green;aspect-ratio:1;min-height:0;%s}</style>"
        "<div id=outer><a href=one></a><a href=two></a>%s</div>",parent[mode],child[mode],
        counts[mode]==3 ? "<a href=three></a>" : "");
    if(n<0 || (size_t)n>=sizeof html)return 1;
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,(size_t)n) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,220*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=220*zoom,height=70*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;const char *hrefs[]={"one","two","three"};
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;const char *target=NULL;
        if(mode==2 || mode==3){if(dx<50 && dy<25)target=hrefs[0];else if(dx<50 && dy>=35 && dy<60)target=hrefs[1];}
        else {int iw=mode==4 ? 30 : 60, step=iw+(mode==7 ? 0 : 10);
            for(int i=0;i<counts[mode];i++)if(dx>=i*step && dx<i*step+iw && dy<60)target=hrefs[i];
        }
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : target ? 0x008000 :
                          dx<widths[mode] && dy<65 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(target ? (!hit || strcmp(sb_view_link_href(view,hit),target)) : hit!=0)errors++;
        }
    }
    printf("intrinsic-columns %d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

/* Flexbox's content-basis calculation ignores the item's main-axis
 * minimum. The final flexed height is then transferred to its auto width. */
static int run_intrinsic_margin(int mode, int zoom, int density) {
    char html[768];
    const char *sizing[] = {"", "", "width:min-content;", "width:max-content;"};
    snprintf(html, sizeof html, "<!doctype html><style>body{margin:0;background:white}"
        "#g{%s display:inline-flex;flex-direction:column;flex-wrap:wrap;height:60px;"
        "gap:10px;background:red}a{display:block;aspect-ratio:1;height:50px;"
        "min-height:0;flex:1 1 %dpx;margin:5px;background:green}</style>"
        "<div id=g><a href=one></a><a href=two></a></div>", sizing[mode], mode == 1 ? 10 : 40);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) ||
       sb_view_set_zoom(view,zoom*100) || sb_view_layout(view,160*zoom)){
        if(view)sb_view_destroy(view);return 1;
    }
    int width=160*zoom,height=65*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        const char *target = NULL;
        if (mode == 1) {
            if (dx>=5 && dx<55 && dy>=5 && dy<20) target="one";
            if (dx>=5 && dx<55 && dy>=40 && dy<55) target="two";
        } else if (dy>=5 && dy<55) {
            if (dx>=5 && dx<55) target="one";
            if (dx>=75 && dx<125) target="two";
        }
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : target ? 0x008000 :
                          dx<((mode == 1 || mode == 2) ? 60 : 130) && dy<60 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(target ? (!hit || strcmp(sb_view_link_href(view,hit),target)) : hit!=0)errors++;
        }
    }
    printf("intrinsic-margin mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_intrinsic_edges(int border_box, int zoom, int density) {
    char html[768];
    snprintf(html, sizeof html, "<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "height:80px;gap:10px;background:red}a{display:block;aspect-ratio:1;height:50px;"
        "min-height:0;flex:1 1 40px;margin:5px;padding:5px;border:2px solid black;"
        "background:green;%s}</style><div id=g><a href=one></a><a href=two></a></div>",
        border_box ? "box-sizing:border-box" : "");
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) ||
       sb_view_set_zoom(view,zoom*100) || sb_view_layout(view,190*zoom)){
        if(view)sb_view_destroy(view);return 1;
    }
    int width=190*zoom,height=85*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        int left=dx>=5 && dx<75 ? 5 : dx>=95 && dx<165 ? 95 : -1;
        const char *target=left>=0 && dy>=5 && dy<75 ? (left==5 ? "one" : "two") : NULL;
        int border=target && (dx<left+2 || dx>=left+68 || dy<7 || dy>=73);
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : target ? (border ? 0 : 0x008000) :
                          dx<(border_box ? 130 : 158) && dy<80 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(target ? (!hit || strcmp(sb_view_link_href(view,hit),target)) : hit!=0)errors++;
        }
    }
    printf("intrinsic-edges border-box=%d zoom=%d density=%d %s errors=%zu\n",border_box,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_intrinsic_min_height(int mode, int zoom, int density) {
    char html[768];
    const char *minima[]={"30px","0px","50px","30px","30px","50%","calc(10px + 25%)","50%"};
    const int widths[]={80,70,100,40,80,80,75,80};
    const char *sizing[]={"", "", "", "width:min-content;", "width:max-content;", "", "", "height:65px;box-sizing:border-box;"};
    snprintf(html, sizeof html, "<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "height:60px;gap:10px;padding-bottom:5px;background:red;%s}a{display:block;aspect-ratio:1}"
        "#a{height:20px;min-height:%s;flex:1 1 20px;background:green}"
        "#b{height:40px;min-height:0;flex:1 1 40px;background:blue}</style>"
        "<div id=g><a id=a href=one></a><a id=b href=two></a></div>", sizing[mode], minima[mode]);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) ||
       sb_view_set_zoom(view,zoom*100) || sb_view_layout(view,150*zoom)){
        if(view)sb_view_destroy(view);return 1;
    }
    int width=150*zoom,height=70*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        const char *target=dy<60 ? (dx<60 ? "one" : dx>=70 && dx<130 ? "two" : NULL) : NULL;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : target ?
                          (!strcmp(target,"one") ? 0x008000 : 0x0000ff) :
                          dx<widths[mode] && dy<65 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(target ? (!hit || strcmp(sb_view_link_href(view,hit),target)) : hit!=0)errors++;
        }
    }
    printf("intrinsic-min-height mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_intrinsic_max_height(int mode, int zoom, int density) {
    char html[768];
    const int minima[]={0,0,30,0,0,0,0}, widths[]={70,40,80,40,70,80,70};
    const char *maxima[]={"20px","0px","20px","20px","20px","50%","calc(5px + 25%)"};
    const int first_size[]={20,0,30,20,20,30,20}, second_x[]={30,0,40,30,30,40,30}, second_y[]={0,10,0,0,0,0,0};
    const int second_size[]={60,50,60,60,60,60,60};
    const char *sizing[]={"", "", "", "width:min-content;", "width:max-content;", "", ""};
    snprintf(html, sizeof html, "<!doctype html><style>body{margin:0;background:white}"
        "#g{%s display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "height:60px;gap:10px;padding-bottom:5px;background:red}a{display:block;aspect-ratio:1}"
        "#a{height:50px;min-height:%dpx;max-height:%s;flex:1 1 40px;background:green}"
        "#b{height:40px;min-height:0;flex:1 1 40px;background:blue}</style>"
        "<div id=g><a id=a href=one></a><a id=b href=two></a></div>", sizing[mode], minima[mode], maxima[mode]);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) ||
       sb_view_set_zoom(view,zoom*100) || sb_view_layout(view,120*zoom)){
        if(view)sb_view_destroy(view);return 1;
    }
    int width=120*zoom,height=70*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        const char *target=dx<first_size[mode] && dy<first_size[mode] ? "one" :
            dx>=second_x[mode] && dx<second_x[mode]+second_size[mode] &&
            dy>=second_y[mode] && dy<second_y[mode]+second_size[mode] ? "two" : NULL;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : target ?
                          (!strcmp(target,"one") ? 0x008000 : 0x0000ff) :
                          dx<widths[mode] && dy<65 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(target ? (!hit || strcmp(sb_view_link_href(view,hit),target)) : hit!=0)errors++;
        }
    }
    printf("intrinsic-max-height mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_intrinsic_auto_min(int mode, int zoom, int density) {
    char html[768];
    const int sizes[]={100,50,70,100,50,100}, first_widths[]={100,50,20,100,50,100};
    const char *minimum[]={"min-height:auto", "min-height:0", "min-height:auto;max-width:20px", "", "min-height:auto", "min-height:auto"};
    const char *sizing[]={"", "", "", "", "width:min-content;", "width:max-content;"};
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{%s display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "height:60px;gap:10px;padding-bottom:5px;background:red}a{display:block;aspect-ratio:1}"
        "#a{height:50px;%s;flex:1 1 10px;background:green}"
        "#b{height:40px;min-height:0;flex:1 1 40px;background:blue}</style>"
        "<div id=g><a id=a href=one></a><a id=b href=two></a></div>",sizing[mode],minimum[mode]);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,120*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=120*zoom,height=70*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        const char *target=dy<10 && dx<first_widths[mode] ? "one" :
                           dy>=20 && dy<60 && dx<sizes[mode] ? "two" : NULL;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : target ?
                          (!strcmp(target,"one") ? 0x008000 : 0x0000ff) :
                          dx<sizes[mode] && dy<65 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(target ? (!hit || strcmp(sb_view_link_href(view,hit),target)) : hit!=0)errors++;
        }
    }
    printf("intrinsic-auto-min mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_intrinsic_cross_min(int mode, int zoom, int density) {
    const int min_width[]={60,30,60,60,60}, parent_width[]={130,90,60,60,130};
    const int item_width[]={60,40,60,60,60}, item_x[]={70,50,0,70,70};
    const int item_y[]={0,0,50,0,0}, parent_height[]={60,60,100,60,60};
    const char *sizing[]={"", "", "", "width:min-content;", "width:max-content;"};
    char html[768];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{%s display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "height:%dpx;gap:10px;padding-bottom:5px;background:red}a{display:block;aspect-ratio:1;"
        "height:40px;min-width:%dpx;flex:0 1 auto;background:green}</style>"
        "<div id=g><a href=one></a><a href=two></a></div>",sizing[mode],parent_height[mode],min_width[mode]);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,160*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=160*zoom,height=110*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        const char *target=dx<item_width[mode] && dy<40 ? "one" :
            dx>=item_x[mode] && dx<item_x[mode]+item_width[mode] &&
            dy>=item_y[mode] && dy<item_y[mode]+40 ? "two" : NULL;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : target ? 0x008000 :
            dx<parent_width[mode] && dy<parent_height[mode]+5 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(target ? (!hit || strcmp(sb_view_link_href(view,hit),target)) : hit!=0)errors++;
        }
    }
    printf("intrinsic-cross-min mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_column_cross_min_layout(int mode, int zoom, int density) {
    const char *minimum[]={"min-height:auto;min-width:30px", "min-height:0;min-width:30px",
                           "min-height:auto;min-width:0", "min-height:auto;min-width:30px"};
    const int first_height[]={50,50,50,20}, second_height[]={40,40,40,30};
    const int first_w[]={60,100,100,100}, first_h[]={60,10,10,20};
    const int second_x[]={70,0,0,0}, second_y[]={0,20,20,30}, second_w[]={60,100,100,100}, second_h[]={60,40,40,30};
    char html[768];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:flex;flex-direction:column;flex-wrap:wrap;width:100px;height:60px;gap:10px;background:red}"
        "a{display:block;aspect-ratio:1}#a{height:%dpx;%s;flex:1 1 10px;background:green}"
        "#b{height:%dpx;min-height:0;flex:1 1 %dpx;background:blue}</style>"
        "<div id=g><a id=a href=one></a><a id=b href=two></a></div>",
        first_height[mode],minimum[mode],second_height[mode],second_height[mode]);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,150*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=150*zoom,height=65*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        const char *target=dx<first_w[mode] && dy<first_h[mode] ? "one" :
            dx>=second_x[mode] && dx<second_x[mode]+second_w[mode] &&
            dy>=second_y[mode] && dy<second_y[mode]+second_h[mode] ? "two" : NULL;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : target ?
            (!strcmp(target,"one") ? 0x008000 : 0x0000ff) : dx<100 && dy<60 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(target ? (!hit || strcmp(sb_view_link_href(view,hit),target)) : hit!=0)errors++;
        }
    }
    printf("column-cross-min-layout mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_intrinsic_cross_expand(int mode, int zoom, int density) {
    const int parent_width[]={100,170}, item_width[]={60,80}, second_x[]={70,90};
    const char *first[]={"height:50px;min-width:30px;flex:1 1 10px", "height:80px;min-width:30px;flex:0 1 auto"};
    const char *second[]={"height:40px;min-height:0;flex:1 1 40px", "height:80px;min-width:30px;flex:0 1 auto"};
    char html[768];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "height:60px;gap:10px;padding-bottom:5px;background:red}a{display:block;aspect-ratio:1}"
        "#a{%s;background:green}#b{%s;background:blue}</style>"
        "<div id=g><a id=a href=one></a><a id=b href=two></a></div>",first[mode],second[mode]);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,190*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=190*zoom,height=70*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        const char *target=dy<60 ? (dx<item_width[mode] ? "one" :
            dx>=second_x[mode] && dx<second_x[mode]+item_width[mode] ? "two" : NULL) : NULL;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : target ?
            (!strcmp(target,"one") ? 0x008000 : 0x0000ff) :
            dx<parent_width[mode] && dy<65 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(target ? (!hit || strcmp(sb_view_link_href(view,hit),target)) : hit!=0)errors++;
        }
    }
    printf("intrinsic-cross-expand mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_indefinite_ratio(int mode, int zoom, int density) {
    const int parent_h[]={50,50,60,30,20}, size[]={50,50,30,30,20};
    const char *parent[]={"", "", "height:60px;", "", ""};
    const char *minimum[]={"10%", "10%", "10%", "0", "20px"};
    const char *maximum[]={"50%", "calc(2px + 5%)", "50%", "30px", "0"};
    char html[768];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{%s display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "align-items:flex-start;background:red}a{display:block;aspect-ratio:1;height:50px;"
        "min-height:%s;max-height:%s;flex:0 1 auto;background:green}</style>"
        "<div id=g><a href=target></a></div>",parent[mode],minimum[mode],maximum[mode]);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,80*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=80*zoom,height=65*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        int linked=dx<size[mode] && dy<size[mode];
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : linked ? 0x008000 :
            dx<size[mode] && dy<parent_h[mode] ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(linked ? (!hit || strcmp(sb_view_link_href(view,hit),"target")) : hit!=0)errors++;
        }
    }
    printf("indefinite-ratio mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_auto_min_edges(int mode, int zoom, int density) {
    const int pw[]={34,20,14,80}, ph[]={34,28,20,20}, iw[]={24,14,14,40}, ih[]={34,28,20,20};
    const char *sizing[]={"", "box-sizing:border-box;", "box-sizing:border-box;", "box-sizing:border-box;"};
    const char *ratio[]={"1/2", "1/2", "1/2", "2"};
    const char *maximum[]={"50%", "50%", "20px", "50%"};
    char html[768];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "align-items:flex-start;background:red}a{display:block;%s aspect-ratio:%s;height:40px;"
        "min-height:auto;max-height:%s;flex:2 1 20px;padding:3px;border:4px solid black;background:green}"
        "</style><div id=g><a href=target></a></div>",sizing[mode],ratio[mode],maximum[mode]);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,100*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=100*zoom,height=40*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        int linked=dx<iw[mode] && dy<ih[mode];
        int border=linked && (dx<4 || dy<4 || dx>=iw[mode]-4 || dy>=ih[mode]-4);
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : linked ? (border ? 0 : 0x008000) :
            dx<pw[mode] && dy<ph[mode] ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(linked ? (!hit || strcmp(sb_view_link_href(view,hit),"target")) : hit!=0)errors++;
        }
    }
    printf("auto-min-edges mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_indefinite_nested(int mode, int zoom, int density) {
    char html[768];
    if (mode==2) snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "align-items:center;align-content:flex-start;gap:4px;background:red}"
        "#item{aspect-ratio:2;height:50px;min-height:20px;max-height:50%%;flex:1 1 40px;"
        "border:2px solid black;background:green}a{display:block;width:5px;height:5px;background:blue}"
        "</style><div id=g><div id=item><a href=target></a></div></div>");
    else snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "align-items:flex-start;background:red;%s}#item{aspect-ratio:1;height:50px;"
        "min-height:10%%;max-height:50%%;flex:0 1 auto;background:green;%s}"
        "a{display:block;width:%d%%;height:10px;background:blue}</style>"
        "<div id=g><div id=item><a href=target></a></div></div>",
        mode==6 ? "overflow:hidden" : "",
        mode==1 ? "overflow:hidden" : mode==4 ? "overflow:clip" : mode==5 ? "overflow:visible" : "",
        mode==1 || mode==3 || mode==4 || mode==5 || mode==6 ? 200 : 100);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,120*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=120*zoom,height=55*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        int linked=mode==2 ? dx>=2 && dx<7 && dy>=2 && dy<7 :
                   dx<((mode==3 || mode==5) ? 100 : 50) && dy<10;
        int border=mode==2 && dx<84 && dy<44 && (dx<2 || dy<2 || dx>=82 || dy>=42);
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : linked ? 0x0000ff : border ? 0 :
            dx<(mode==2 ? 84 : 50) && dy<(mode==2 ? 44 : 50) ? 0x008000 :
            mode==2 && dx<104 && dy<44 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(linked ? (!hit || strcmp(sb_view_link_href(view,hit),"target")) : hit!=0)errors++;
        }
    }
    printf("indefinite-nested mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_nested_intrinsic_width(int mode, int zoom, int density) {
    const char *item_extra[]={"", "", "min-width:0;"};
    const char *child_width[]={"20px", "100%", "20px"};
    const int box_width[]={30,10,10};
    char html[768];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "align-items:flex-start;background:red}#item{aspect-ratio:1;height:50px;min-height:0;"
        "max-height:0;flex:0 1 auto;padding:3px;border:2px solid black;background:green;%s}"
        "a{display:block;width:%s;height:1px;background:blue;%s}</style>"
        "<div id=g><div id=item><a href=target></a></div></div>",item_extra[mode],child_width[mode],
        mode==2 ? "visibility:hidden" : "");
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,50*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=50*zoom,height=15*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        int linked=mode==0 && dx>=5 && dx<25 && dy==5;
        int inside=dx<box_width[mode] && dy<10;
        int border=inside && (dx<2 || dx>=box_width[mode]-2 || dy<2 || dy>=8);
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : linked ? 0x0000ff :
                          inside ? (border ? 0 : 0x008000) : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(linked ? (!hit || strcmp(sb_view_link_href(view,hit),"target")) : hit!=0)errors++;
        }
    }
    printf("nested-intrinsic-width mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_collapsed_nested_width(int nested, int zoom, int density) {
    char html[768];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "align-items:flex-start;padding-bottom:10px;background:red}#item{aspect-ratio:1;"
        "height:50px;min-height:0;max-height:0;flex:0 1 auto;background:green}"
        "a{display:block;width:20px;height:5px;visibility:hidden}span{display:block;width:40px;height:1px}</style>"
        "<div id=g><div id=item><a href=target>%s</a></div></div>",nested ? "<span></span>" : "");
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,40*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=40*zoom,height=15*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : dx<20 && dy<10 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width && sb_view_link_at(view,x,y))errors++;
    }
    printf("collapsed-nested-width nested=%d zoom=%d density=%d %s errors=%zu\n",nested,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_cyclic_percent_child(int mode, int zoom, int density) {
    const char *basis[]={"1", "1 1 0px", "1 1 auto"};
    char html[768];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "align-items:flex-start;padding-bottom:10px;background:red}#item{aspect-ratio:1;"
        "height:50px;min-height:0;flex:%s;background:green}"
        "a{display:block;width:100%%;height:5px;background:blue}</style>"
        "<div id=g><div id=item><a href=target></a></div></div>",basis[mode]);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,70*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=70*zoom,height=65*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        int linked=mode==2 && dx<50 && dy<5;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : linked ? 0x0000ff :
            mode==2 && dx<50 && dy<50 ? 0x008000 :
            dx<50 && dy<(mode==2 ? 60 : 10) ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(linked ? (!hit || strcmp(sb_view_link_href(view,hit),"target")) : hit!=0)errors++;
        }
    }
    printf("cyclic-percent-child mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_nested_auto_edges(int mode, int zoom, int density) {
    const char *child_width[]={"5px","100%"};
    const int item_width[]={13,10}, item_height[]={26,20}, link_width[]={5,2};
    char html[768];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "align-items:flex-start;background:red}#item{box-sizing:border-box;aspect-ratio:1/2;"
        "height:40px;min-height:auto;max-height:50%%;flex:2 1 20px;border:4px solid black;background:green}"
        "a{display:block;width:%s;height:5px;background:blue}</style>"
        "<div id=g><div id=item><a href=target></a></div></div>",child_width[mode]);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,40*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=40*zoom,height=30*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        int linked=dx>=4 && dx<4+link_width[mode] && dy>=4 && dy<9;
        int inside=dx<item_width[mode] && dy<item_height[mode];
        int border=inside && (dx<4 || dy<4 || dx>=item_width[mode]-4 || dy>=item_height[mode]-4);
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : linked ? 0x0000ff :
            inside ? (border ? 0 : 0x008000) : dx<20 && dy<item_height[mode] ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(linked ? (!hit || strcmp(sb_view_link_href(view,hit),"target")) : hit!=0)errors++;
        }
    }
    printf("nested-auto-edges mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_nested_edge_cap(int mode, int zoom, int density) {
    const char *basis[]={"1", "1 1 auto", "1"};
    const char *minimum[]={"auto", "auto", "20px"};
    char html[768];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "align-items:flex-start;background:red}#item{box-sizing:border-box;aspect-ratio:2;"
        "height:20px;min-height:%s;max-height:10%%;flex:%s;max-width:120px;padding:3px;"
        "border:4px solid black;margin:5px;background:green}a{display:block;width:5px;height:5px;"
        "padding:3px;border:2px solid black;margin:2px;visibility:hidden}</style>"
        "<div id=g><div id=item><a href=target></a></div></div>",minimum[mode],basis[mode]);
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,70*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=70*zoom,height=35*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        int item=dx>=5 && dx<45 && dy>=5 && dy<25;
        int border=item && (dx<9 || dx>=41 || dy<9 || dy>=21);
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : item ? (border ? 0 : 0x008000) :
                          dx<50 && dy<30 ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width && sb_view_link_at(view,x,y))errors++;
    }
    printf("nested-edge-cap mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_inline_overflow_overlap(int clipped, int zoom, int density) {
    char html[768];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:inline-flex;vertical-align:top;flex-direction:column;flex-wrap:wrap;"
        "align-items:flex-start;background:red}.item{aspect-ratio:1;height:50px;min-height:0;"
        "flex:0 1 auto;background:green;%s}a{display:block;width:100%%;height:80px;background:blue}"
        ".next{aspect-ratio:1;height:50px;min-height:0;flex:0 1 auto;background:yellow}</style>"
        "<div id=g><div class=item><a href=target></a></div><div class=next></div></div>",
        clipped ? "overflow:hidden" : "");
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,70*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=70*zoom,height=105*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        int linked=dx<50 && dy<50;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : linked ? 0x0000ff :
            dx<50 && dy>=50 && dy<100 ? 0xffff00 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(linked ? (!hit || strcmp(sb_view_link_href(view,hit),"target")) : hit!=0)errors++;
        }
    }
    printf("inline-overflow-overlap clipped=%d zoom=%d density=%d %s errors=%zu\n",clipped,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_flex_item_overflow(int mode, int zoom, int density) {
    const int parent_w[]={100,100,100,100,100,75,100,100};
    const int parent_h[]={50,50,50,50,50,50,50,100};
    const int link_w[]={100,100,100,50,50,75,50,50};
    const int link_h[]={10,10,10,10,10,10,10,50};
    const char *display=mode==2 ? "inline-flex" : "flex";
    const char *direction=mode==1 || mode==4 || mode==7 ? "column" : "row";
    const char *item_overflow=mode==3 ? "overflow:hidden;" : mode==4 ? "overflow:clip;" : "";
    char html[1024];
    snprintf(html,sizeof html,"<!doctype html><style>body{margin:0;background:white}"
        "#g{display:%s;vertical-align:top;flex-direction:%s;width:%dpx;height:%dpx;"
        "align-items:flex-start;background:red;%s}.item{width:50px;height:50px;flex:none;"
        "background:green;%s}a{display:block;width:%d%%;height:%dpx;background:blue}"
        ".next{width:50px;height:50px;flex:none;background:yellow}</style>"
        "<div id=g><div class=item><a href=target></a></div>%s</div>",
        display,direction,parent_w[mode],parent_h[mode],mode==5 ? "overflow:hidden;" : "",
        item_overflow,mode==7 ? 100 : 200,mode==7 ? 80 : 10,mode>=6 ? "<div class=next></div>" : "");
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) || sb_view_set_zoom(view,zoom*100) ||
       sb_view_layout(view,120*zoom)){if(view)sb_view_destroy(view);return 1;}
    int width=120*zoom,height=105*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        int linked=dx<link_w[mode] && dy<link_h[mode];
        int sibling=mode==6 ? dx>=50 && dx<100 && dy<50 :
                    mode==7 && dx<50 && dy>=50 && dy<100;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : linked ? 0x0000ff :
            sibling ? 0xffff00 : dx<50 && dy<50 ? 0x008000 :
            dx<parent_w[mode] && dy<parent_h[mode] ? 0xff0000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(linked ? (!hit || strcmp(sb_view_link_href(view,hit),"target")) : hit!=0)errors++;
        }
    }
    printf("flex-item-overflow mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static int run_content_basis_ratio(int mode, int zoom, int density) {
    const char *align[] = {"flex-start", "center", "flex-end", "stretch", "stretch", "stretch"};
    const char *item[] = {
        "aspect-ratio:1;min-height:100px;flex:1 0 auto",
        "aspect-ratio:2;max-width:80px;flex:1 0 40px",
        "aspect-ratio:1/2;flex:1 0 40px",
        "aspect-ratio:2;flex:1 0 40px",
        "aspect-ratio:1;max-width:80px;flex:1 0 40px",
        "aspect-ratio:1;min-width:80px;flex:1 0 40px"
    };
    const int left[] = {0, 60, 150, 0, 0, 0};
    const int item_width[] = {100, 80, 50, 60, 80, 80};
    const int container_width[] = {200, 200, 200, 60, 200, 60};
    char html[1024];
    snprintf(html, sizeof html, "<style>body{margin:0;background:white}#g{display:flex;"
        "flex-direction:column;align-items:%s;width:%dpx;height:200px}"
        "#a{display:block;%s;background:green}"
        "#a div{width:1px}#b{flex:1 0 %s}</style><div id=g>"
        "<a id=a href=target><div></div></a><div id=b></div></div>",
        align[mode], container_width[mode], item[mode], mode ? "40px" : "1px");
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,strlen(html)) ||
       sb_view_set_zoom(view,zoom*100) || sb_view_layout(view,220*zoom)){
        if(view)sb_view_destroy(view);return 1;
    }
    int width=220*zoom,height=210*zoom,stride=width*density+3;
    size_t count=(size_t)stride*height*density;
    uint32_t *pixels=malloc(count*sizeof *pixels);if(!pixels){sb_view_destroy(view);return 1;}
    for(size_t i=0;i<count;i++)pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    if(desk_canvas_init_scaled(&canvas,pixels,width,height,stride,density) ||
       sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,width,height},0)){
        free(pixels);sb_view_destroy(view);return 1;
    }
    size_t errors=0;
    for(int y=0;y<height*density;y++)for(int x=0;x<stride;x++){
        int dx=x/density/zoom,dy=y/density/zoom;
        int linked=dx>=left[mode] && dx<left[mode]+item_width[mode] && dy<100;
        uint32_t expected=x>=width*density ? 0xaaaaaaaa : linked ? 0x008000 : 0xffffff;
        if(pixels[(size_t)y*stride+x]!=expected)errors++;
        if(density==1 && x<width){size_t hit=sb_view_link_at(view,x,y);
            if(linked ? (!hit || strcmp(sb_view_link_href(view,hit),"target")) : hit!=0)errors++;
        }
    }
    printf("content-basis-ratio mode=%d zoom=%d density=%d %s errors=%zu\n",mode,zoom,density,errors ? "FAIL" : "PASS",errors);
    free(pixels);sb_view_destroy(view);return errors!=0;
}

static sb_metrics fixed_measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text)*size,size,0};
}
static int run_text_case(int zoom) {
    const char *html="<style>body{margin:0;font-size:10px}#outer{display:flex;"
        "flex-direction:column;flex-wrap:wrap;width:50px;height:100px}"
        "#inner{aspect-ratio:1/1;min-height:0;height:50px;flex:1}</style>"
        "<div id=outer><div id=inner>aaa bbb</div></div>";
    sb_view *view=sb_view_create(fixed_measure,NULL,NULL);
    if (!view || sb_view_load_html(view,html,strlen(html)) ||
        sb_view_set_zoom(view,100*zoom) || sb_view_layout(view,150*zoom)) {
        if (view) sb_view_destroy(view);
        return 1;
    }
    int ok=sb_view_find(view,"aaa",0), first=sb_view_selection_y(view);
    ok=ok && sb_view_find(view,"bbb",0);
    int second=sb_view_selection_y(view);
    ok=ok && first>=0 && first==second;
    printf("relaid-text zoom=%d %s first=%d second=%d\n",zoom,ok ? "PASS" : "FAIL",first,second);
    sb_view_destroy(view);
    return !ok;
}

/* The staging eligibility cap keeps large containers on the old path. */
static int run_item_bound(int count) {
    char html[12000];
    int len=snprintf(html,sizeof html,
        "<style>body{margin:0}#g{display:flex;flex-direction:column;flex-wrap:wrap;"
        "width:50px;height:100px}.i{aspect-ratio:1;height:50px;min-height:0;"
        "flex:1;background:green}</style><div id=g>");
    if(len<0 || (size_t)len>=sizeof html)return 1;
    for(int i=0;i<count;i++){
        int n=snprintf(html+len,sizeof html-(size_t)len,"<div class=i></div>");
        if(n<0 || (size_t)n>=sizeof html-(size_t)len)return 1;
        len+=n;
    }
    if((size_t)len+6>=sizeof html)return 1;
    memcpy(html+len,"</div>",7);len+=6;
    sb_view *view=sb_srvrui_create(NULL);
    if(!view || sb_view_load_html(view,html,(size_t)len) || sb_view_layout(view,50)){
        if(view)sb_view_destroy(view);return 1;
    }
    uint32_t pixels[50*100]; struct desk_canvas canvas;
    int ok=!desk_canvas_init(&canvas,pixels,50,100,50) &&
           !sb_srvrui_paint(view,&canvas,(struct desk_rect){0,0,50,100},0) &&
           pixels[0]==0x008000 && pixels[49*50+49]==0x008000 && sb_view_height(view)>=100;
    printf("item-bound %d %s\n",count,ok ? "PASS" : "FAIL");
    sb_view_destroy(view);return !ok;
}

/* A failed candidate layout must leave the previous committed frame usable. */
static int run_command_budget(void) {
    const char *old="<title>before</title><style>body{margin:0}</style>"
        "<a href=old style='display:block;width:10px;height:10px;background:red'></a>";
    const char *next="<title>after</title><style>body{margin:0}#outer{display:flex;"
        "flex-direction:column;flex-wrap:wrap;width:50px;height:100px}"
        ".item{aspect-ratio:1;min-height:0;height:50px;flex:1;background:green}"
        ".child{width:100%;height:10px;background:blue}</style><div id=outer>"
        "<div class=item><div class=child></div></div><div class=item><div class=child></div></div>"
        "<div class=item><div class=child></div></div></div>";
    sb_limits limits=sb_default_limits(); limits.commands=12;
    sb_view *view=sb_srvrui_create(&limits);
    if (!view || sb_view_load_html(view,old,strlen(old)) || sb_view_layout(view,150)) {
        if (view) sb_view_destroy(view);
        return 1;
    }
    int height=sb_view_height(view);
    size_t old_link=sb_view_link_at(view,2,2);
    int ok=old_link && !strcmp(sb_view_link_href(view,old_link),"old");
    ok=ok && sb_view_load_html(view,next,strlen(next))==-1;
    ok=ok && sb_view_error(view) && strstr(sb_view_error(view),"limit");
    size_t hit=sb_view_link_at(view,2,2);
    ok=ok && !strcmp(sb_view_title(view),"before") && sb_view_height(view)==height &&
       hit && !strcmp(sb_view_link_href(view,hit),"old");
    printf("command-budget rollback %s\n",ok ? "PASS" : "FAIL");
    sb_view_destroy(view);return !ok;
}

static int run_memory_budget(void) {
    const char *old="<title>before</title><style>body{margin:0}</style>"
        "<a href=old style='display:block;width:10px;height:10px;background:red'></a>";
    const char *next="<title>after</title><style>body{margin:0}#outer{display:flex;"
        "flex-direction:column;flex-wrap:wrap;width:50px;height:100px}"
        "#item{display:block;aspect-ratio:1;min-height:0;height:50px;flex:1;background:green}"
        "#child{width:100%;height:10px;background:blue}</style>"
        "<div id=outer><a id=item href=target><div id=child></div></a></div>";
    int failed=0,succeeded=0,errors=0;
    for(size_t bytes=16384;bytes<=262144;bytes+=4096) {
        sb_limits limits=sb_default_limits();limits.memory_bytes=bytes;
        sb_view *view=sb_srvrui_create(&limits);
        if(!view)continue;
        if(sb_view_load_html(view,old,strlen(old)) || sb_view_layout(view,150)){
            sb_view_destroy(view);continue;
        }
        int old_height=sb_view_height(view);
        if(sb_view_load_html(view,next,strlen(next))) {
            size_t hit=sb_view_link_at(view,2,2);
            if(!sb_view_error(view) || !strstr(sb_view_error(view),"memory") ||
               strcmp(sb_view_title(view),"before") || sb_view_height(view)!=old_height ||
               !hit || strcmp(sb_view_link_href(view,hit),"old")) errors++;
            failed++;
        } else {
            size_t hit=sb_view_link_at(view,75,2);
            if(strcmp(sb_view_title(view),"after") || !hit || strcmp(sb_view_link_href(view,hit),"target"))errors++;
            succeeded++;
        }
        sb_view_destroy(view);
        if(failed && succeeded)break;
    }
    int ok=failed && succeeded && !errors;
    printf("memory-budget rollback %s failed=%d succeeded=%d errors=%d\n",ok ? "PASS" : "FAIL",failed,succeeded,errors);
    return !ok;
}

static int run_repeated_reflow(void) {
    const char *html="<style>body{margin:0}#outer{display:flex;flex-direction:column;"
        "flex-wrap:wrap;width:50px;height:100px}#item{display:block;aspect-ratio:1;"
        "min-height:0;height:50px;flex:1;background:green}"
        "#child{width:100%;height:10px;background:blue}</style>"
        "<div id=outer><a id=item href=target><div id=child></div></a></div>";
    sb_limits limits=sb_default_limits();limits.memory_bytes=256*1024;
    sb_view *view=sb_srvrui_create(&limits);
    if(!view || sb_view_load_html(view,html,strlen(html))){if(view)sb_view_destroy(view);return 1;}
    int ok=1;
    for(int i=0;i<100 && ok;i++){
        if(sb_view_layout(view,i%2 ? 150 : 149))ok=0;
        else {size_t hit=sb_view_link_at(view,75,2);
            if(!hit || strcmp(sb_view_link_href(view,hit),"target"))ok=0;
        }
    }
    printf("repeated bounded reflow %s\n",ok ? "PASS" : "FAIL");
    sb_view_destroy(view);return !ok;
}

int main(void) {
    int failures=run_command_budget();
    failures+=run_memory_budget();
    failures+=run_repeated_reflow();
    failures+=run_item_bound(256);
    failures+=run_item_bound(257);
    for (int z=1; z<=2; ++z) failures+=run_text_case(z);
    for (int zoom=1; zoom<=2; ++zoom) for (int density=1; density<=2; ++density) {
        for(int mode=0;mode<4;mode++)failures+=run_intrinsic_margin(mode,zoom,density);
        for(int mode=0;mode<2;mode++)failures+=run_intrinsic_edges(mode,zoom,density);
        for(int mode=0;mode<8;mode++)failures+=run_intrinsic_min_height(mode,zoom,density);
        for(int mode=0;mode<7;mode++)failures+=run_intrinsic_max_height(mode,zoom,density);
        for(int mode=0;mode<6;mode++)failures+=run_intrinsic_auto_min(mode,zoom,density);
        for(int mode=0;mode<5;mode++)failures+=run_intrinsic_cross_min(mode,zoom,density);
        for(int mode=0;mode<4;mode++)failures+=run_column_cross_min_layout(mode,zoom,density);
        for(int mode=0;mode<2;mode++)failures+=run_intrinsic_cross_expand(mode,zoom,density);
        for(int mode=0;mode<5;mode++)failures+=run_indefinite_ratio(mode,zoom,density);
        for(int mode=0;mode<4;mode++)failures+=run_auto_min_edges(mode,zoom,density);
        for(int mode=0;mode<7;mode++)failures+=run_indefinite_nested(mode,zoom,density);
        for(int mode=0;mode<2;mode++)failures+=run_inline_overflow_overlap(mode,zoom,density);
        for(int mode=0;mode<8;mode++)failures+=run_flex_item_overflow(mode,zoom,density);
        for(int mode=0;mode<3;mode++)failures+=run_nested_intrinsic_width(mode,zoom,density);
        for(int mode=0;mode<2;mode++)failures+=run_collapsed_nested_width(mode,zoom,density);
        for(int mode=0;mode<3;mode++)failures+=run_cyclic_percent_child(mode,zoom,density);
        for(int mode=0;mode<2;mode++)failures+=run_nested_auto_edges(mode,zoom,density);
        for(int mode=0;mode<3;mode++)failures+=run_nested_edge_cap(mode,zoom,density);
        for(int mode=0;mode<6;mode++)failures+=run_content_basis_ratio(mode,zoom,density);
        for(int mode=0;mode<10;mode++)failures+=run_intrinsic_columns(mode,zoom,density);
        failures+=run_overlap_case(zoom,density);
        failures+=run_order_case(zoom,density);
        failures+=run_link_case(0,zoom,density);
        failures+=run_link_case(1,zoom,density);
        failures+=run_link_case(2,zoom,density);
        failures+=run_case("nowrap-control","","",50,zoom,density,0);
        failures+=run_case("fixed-width-control","flex-wrap:wrap;width:100px","",100,zoom,density,0);
        failures+=run_case("wrapped-ratio","flex-wrap:wrap","",100,zoom,density,0);
        failures+=run_case("wrapped-percent-child","flex-wrap:wrap","",100,zoom,density,1);
        failures+=run_case("wrapped-block-percent-child","display:flex;width:50px;flex-wrap:wrap","",100,zoom,density,1);
        failures+=run_case("wrapped-start","flex-wrap:wrap;align-items:flex-start","",100,zoom,density,0);
        failures+=run_case("wrapped-basis","flex-wrap:wrap","height:auto;flex:1 1 50px",100,zoom,density,0);
    }
    return failures ? 1 : 0;
}
