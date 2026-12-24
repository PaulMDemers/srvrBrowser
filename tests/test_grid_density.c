#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The same 65px two-track layout as the limits gallery, with links and
 * 100%-sized children. Constants below are painted edges measured in Chrome
 * at 1x, 2x and 4x physical scale, not rounded logical dimensions. */
static const char columns[] =
    "<!doctype html><style>body{margin:0;background:white;padding:18px}"
    "a,span{display:block}.child{width:100%;height:100%;background:#126e72}"
    ".g{width:65px;height:104px;display:grid;grid-template-columns:1fr 1fr;"
    "gap:4px;background:#edf1f5;float:left;margin-right:6px}"
    ".a{width:60%;min-width:60%;background:#126e72}"
    ".limit{width:100%;min-width:0;max-width:60%}.rail{background:#e9b44c}</style>"
    "<div class=g><a class=a href=item0><span class=child></span></a><div class=rail></div></div>"
    "<div class=g><a class='a limit' href=item1><span class=child></span></a><div class=rail></div></div>"
    "<div class=g><div class=rail></div><a class=a href=item2><span class=child></span></a></div>"
    "<div class=g><div class=rail></div><a class='a limit' href=item3><span class=child></span></a></div>";
static const char rows[] =
    "<!doctype html><style>body{margin:0;background:white;padding:18px}"
    "a,span{display:block}.child{width:100%;height:100%;background:#126e72}"
    ".g{width:104px;height:65px;display:grid;grid-template-rows:1fr 1fr;"
    "gap:4px;background:#edf1f5;float:left;margin-right:6px}"
    ".a{height:60%;min-height:60%;background:#126e72}"
    ".limit{height:100%;min-height:0;max-height:60%}.rail{background:#e9b44c}</style>"
    "<div class=g><a class=a href=row0><span class=child></span></a><div class=rail></div></div>"
    "<div class=g><div class=rail></div><a class='a limit' href=row1><span class=child></span></a></div>";
static const char clipped[] =
    "<!doctype html><style>body{margin:0;background:white;padding:18px}"
    "a,span{display:block}.g{width:65px;height:65px;display:grid;grid-template-columns:1fr 1fr;"
    "grid-template-rows:65px;gap:4px;background:#edf1f5}"
    ".a{width:60%;height:100%;min-width:60%;box-sizing:border-box;border:1px solid black;"
    "overflow:hidden;background:#126e72}.wide{width:200%;height:100%;background:#126e72}"
    ".rail{background:#e9b44c}</style>"
    "<div class=g><a class=a href=clip><span class=wide></span></a><div class=rail></div></div>";

enum { WHITE=0xffffff, TEAL=0x126e72, RAIL=0xe9b44c, GRID=0xedf1f5, BLACK=0, CANARY=0xaaaaaaaa };
static int factor_index(int f) { assert(f == 1 || f == 2 || f == 4); return f == 1 ? 0 : f == 2 ? 1 : 2; }
static uint32_t expected_pixel(int mode, int f, int x, int y) {
    int k = factor_index(f);
    static const int first_end[3][2] = {{36,107},{73,215},{145,429}};
    static const int later_start[3][2] = {{195,266},{389,531},{778,1062}};
    static const int later_end[3][2] = {{213,284},{426,568},{851,1135}};
    static const int rail_start[3][2] = {{53,124},{105,247},{210,494}};
    static const int rail_end[3][2] = {{191,262},{381,523},{762,1046}};
    static const int item_end[3] = {36,73,145};
    static const int second_start[3] = {53,105,210};
    static const int second_item_end[3] = {71,142,283};
    static const int second_rail_end[3] = {49,97,194};
    if (mode == 0 && y >= 18*f && y < 122*f) {
        for (int i=0;i<4;++i) {
            int left=(18+71*i)*f, right=left+65*f;
            if (x < left || x >= right) continue;
            if (i < 2) {
                if (x < first_end[k][i]) return TEAL;
                if (x >= rail_start[k][i]) return RAIL;
            } else {
                int j=i-2;
                if (x < rail_end[k][j]) return RAIL;
                if (x >= later_start[k][j] && x < later_end[k][j]) return TEAL;
            }
            return GRID;
        }
    } else if (mode == 1) {
        for (int i=0;i<2;++i) {
            int left=(18+110*i)*f, right=left+104*f;
            if (x < left || x >= right || y < 18*f || y >= 83*f) continue;
            if (!i) {
                if (y < item_end[k]) return TEAL;
                if (y >= second_start[k]) return RAIL;
            } else {
                if (y < second_rail_end[k]) return RAIL;
                if (y >= second_start[k] && y < second_item_end[k]) return TEAL;
            }
            return GRID;
        }
    } else if (mode == 2 && x >= 18*f && x < 83*f && y >= 18*f && y < 83*f) {
        if (x < item_end[k]) {
            if (x < 19*f || x >= item_end[k]-f || y < 19*f || y >= 82*f) return BLACK;
            return TEAL;
        }
        return x >= second_start[k] ? RAIL : GRID;
    }
    return WHITE;
}

static void hit(const sb_view *view, struct desk_rect frame, int scroll, int x, int y, const char *href) {
    size_t n=sb_srvrui_link_at(view, frame, scroll, frame.x+x, frame.y+y-scroll);
    assert(n && !strcmp(sb_view_link_href(view,n),href));
}

static void check(int mode, int zoom, int density) {
    const char *html = mode == 0 ? columns : mode == 1 ? rows : clipped;
    int factor = zoom*density, width=320*zoom, height=140*zoom, stride=width*density+5;
    size_t count=(size_t)stride*height*density;
    uint32_t *full=malloc(count*sizeof *full); assert(full);
    for(size_t i=0;i<count;++i) full[i]=CANARY;
    sb_view *view=sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view,html,strlen(html)) &&
           !sb_view_set_zoom(view,100*zoom) && !sb_view_layout(view,width));
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas,full,width,height,stride,density));
    struct desk_rect frame={0,0,width,height};
    assert(!sb_srvrui_paint(view,&canvas,frame,0));
    for(int y=0;y<height*density;++y) for(int x=0;x<stride;++x) {
        uint32_t want=x>=width*density ? CANARY : expected_pixel(mode,factor,x,y);
        if (full[(size_t)y*stride+x] != want) {
            fprintf(stderr,"mode=%d zoom=%d density=%d pixel=(%d,%d) got=%06x expected=%06x\n",
                    mode,zoom,density,x,y,(unsigned)full[(size_t)y*stride+x],(unsigned)want);
            assert(!"Chrome color mismatch");
        }
    }
    if (mode==0) {
        hit(view,frame,0,25*zoom,38*zoom,"item0");
        hit(view,frame,0,200*zoom,38*zoom,"item2");
    } else if (mode==1) {
        hit(view,frame,0,38*zoom,25*zoom,"row0");
        hit(view,frame,0,148*zoom,60*zoom,"row1");
    } else {
        hit(view,frame,0,25*zoom,38*zoom,"clip");
        assert(!sb_srvrui_link_at(view,frame,0,40*zoom,38*zoom));
    }
    /* Scroll into a translated frame. The second paint is restricted to a
     * logical dirty rectangle and must leave all other physical pixels and
     * stride canaries untouched. */
    struct desk_rect shifted={7,11,width,110*zoom}, dirty={17,21,100*zoom,60*zoom};
    int scroll=9*zoom, cw=width+14, ch=shifted.y+shifted.h+7, cs=cw*density+5;
    size_t total=(size_t)cs*ch*density;
    uint32_t *translated=malloc(total*sizeof *translated), *partial=malloc(total*sizeof *partial);
    assert(translated && partial);
    for(size_t i=0;i<total;++i) translated[i]=partial[i]=CANARY;
    assert(!desk_canvas_init_scaled(&canvas,translated,cw,ch,cs,density));
    assert(!sb_srvrui_paint(view,&canvas,shifted,scroll));
    for(int y=0;y<ch*density;++y) for(int x=0;x<cs;++x) {
        uint32_t want=CANARY;
        if(x>=shifted.x*density && x<(shifted.x+shifted.w)*density &&
           y>=shifted.y*density && y<(shifted.y+shifted.h)*density) {
            int docx=x-shifted.x*density, docy=y-shifted.y*density+scroll*density;
            want=expected_pixel(mode,factor,docx,docy);
        }
        assert(translated[(size_t)y*cs+x]==want);
    }
    assert(!desk_canvas_init_scaled(&canvas,partial,cw,ch,cs,density));
    desk_clip(&canvas,dirty);
    assert(!sb_srvrui_paint(view,&canvas,shifted,scroll));
    for(int y=0;y<ch*density;++y) for(int x=0;x<cs;++x) {
        bool inside=x>=dirty.x*density && x<(dirty.x+dirty.w)*density &&
                    y>=dirty.y*density && y<(dirty.y+dirty.h)*density &&
                    x>=shifted.x*density && x<(shifted.x+shifted.w)*density &&
                    y>=shifted.y*density && y<(shifted.y+shifted.h)*density;
        assert(partial[(size_t)y*cs+x]==(inside ? translated[(size_t)y*cs+x] : CANARY));
    }
    if(mode==0) hit(view,shifted,scroll,25*zoom,38*zoom,"item0");
    else if(mode==1) hit(view,shifted,scroll,148*zoom,60*zoom,"row1");
    else hit(view,shifted,scroll,25*zoom,38*zoom,"clip");
    free(partial); free(translated); free(full); sb_view_destroy(view);
    printf("mode=%d zoom=%d density=%d: pixels, scroll, damage and hits pass\n",mode,zoom,density);
}
/* The weighted tracks share one fr unit. At 200% zoom, the centered
 * item's final y edge is 197.75, landing at physical pixel 396 on 2x. */
static void weighted_tracks(void) {
    const char html[] = "<style>body{margin:0}.g{display:grid;width:97px;height:103px;"
        "grid-template-columns:1fr 7fr 2fr;grid-template-rows:1fr 7fr 2fr;background:red}"
        ".a{grid-column:3;grid-row:3;width:60%;height:60%;justify-self:center;"
        "align-self:center;background:green}</style><div class=g><div class=a></div></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    assert(!sb_view_set_zoom(v, 200) && !sb_view_layout(v, 194));
    uint32_t *pixels = malloc(388 * 412 * sizeof *pixels);
    struct desk_canvas canvas;
    assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, 194, 206, 388, 2));
    assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
    for (int y = 0; y < 412; ++y) for (int x = 0; x < 388; ++x) {
        bool green = x >= 326 && x < 372 && y >= 346 && y < 396;
        assert(pixels[y * 388 + x] == (green ? 0x008000 : 0xff0000));
    }
    free(pixels);
    sb_view_destroy(v);
}
int main(void) {
    weighted_tracks();
    for(int mode=0;mode<3;++mode) for(int z=1;z<=2;++z) for(int d=1;d<=2;++d) check(mode,z,d);
    return 0;
}
