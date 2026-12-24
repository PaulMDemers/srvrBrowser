#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static const char html[] = "<style>body{margin:0;background:white}"
    ".grid{display:grid;width:60px;height:64px;grid-auto-columns:50%;"
    "grid-auto-rows:10px 20px;gap:2px;align-content:start;overflow:hidden;background:#eeeeee}"
    ".grid.keep{grid-template:none / none}"
    ".grid.changed{grid-auto-columns:40px;grid-auto-rows:15px 5px}"
    ".grid.range{--rows:minmax(25%,10px) minmax(0,2em);font-size:10px;"
    "grid-auto-rows:var(--rows);grid-auto-columns:minmax(75%,2em)}"
    ".grid.reset{grid:none / none;align-content:stretch}"
    "a{display:block}.a{background:#aa0000}.b{background:#0000aa}"
    ".c{background:#008800;width:70px}</style>"
    "<div id=grid class=grid><a class=a href=a></a><a class=b href=b></a>"
    "<a class=c href=c></a></div>";
static const char script[] =
    "let g=document.querySelector('#grid');"
    "function keep(){g.classList.add('keep');return g.classList.contains('keep');}"
    "function change(){g.classList.remove('keep');g.classList.add('changed');return g.classList.contains('changed');}"
    "function range(){g.classList.add('range');return g.classList.contains('range');}"
    "function clearRange(){g.classList.remove('range');return g.className==='grid';}"
    "function reset(){g.classList.remove('changed');g.classList.add('reset');return g.classList.contains('reset');}"
    "function restore(){g.classList.remove('reset');return g.className==='grid';}";
static void stage(sb_script_realm *realm,const char *name) {
    sb_script_result result={0};
    assert(sb_script_realm_call(realm,name,strlen(name),&result)==SB_SCRIPT_OK);
    assert(result.kind==SB_SCRIPT_BOOLEAN && result.number==1); sb_script_result_dispose(&result);
}
/* Check every pixel, including the clipped over-wide last link and blank gaps. */
static void check(sb_view *v,int mode,int zoom,int scale) {
    int width=80*zoom,height=80*zoom,w=60*zoom,h=64*zoom,gap=2*zoom;
    assert(!sb_view_set_zoom(v,zoom*100) && !sb_view_layout(v,width));
    int stride=width*scale+3; size_t count=(size_t)stride*height*scale;
    uint32_t *pixels=malloc(count*sizeof(*pixels)); assert(pixels);
    for(size_t i=0;i<count;++i) pixels[i]=0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas,pixels,width,height,stride,scale));
    assert(!sb_srvrui_paint(v,&canvas,(struct desk_rect){0,0,width,height},0));
    int col=(mode==2 ? 40 : mode==3 ? 60 : mode==4 ? 45 : 30)*zoom;
    int row0=(mode==2 ? 15 : mode==3 ? 20 : mode==4 ? 16 : 10)*zoom;
    int row1=(mode==2 ? 5 : 20)*zoom;
    int row2=(mode==2 ? 15 : mode==3 ? 20 : mode==4 ? 16 : 10)*zoom;
    int ys[]={0,row0+gap,row0+row1+2*gap};
    int hs[]={row0,row1,row2};
    const uint32_t colors[]={0xaa0000,0x0000aa,0x008800};
    const char *href[]={"a","b","c"};
    for(int y=0;y<height*scale;++y) for(int x=0;x<stride;++x) {
        int dx=x/scale,dy=y/scale; uint32_t expected=0xffffff; const char *target=NULL;
        if(x>=width*scale) expected=0xaaaaaaaa;
        else if(dx<w && dy<h) {
            expected=0xeeeeee;
            for(int i=0;i<3;++i) if(dy>=ys[i] && dy<ys[i]+hs[i] && dx<(i==2?w:col)) {
                expected=colors[i]; target=href[i];
            }
        }
        assert(pixels[(size_t)y*stride+x]==expected);
        if(scale==1 && x<width) {
            size_t hit=sb_view_link_at(v,x,y);
            if(target) assert(hit && !strcmp(sb_view_link_href(v,hit),target));
            else assert(!hit);
        }
    }
    free(pixels);
}
static void all(sb_view *v,int mode) {
    for(int zoom=1;zoom<=2;++zoom) for(int scale=1;scale<=2;++scale) check(v,mode,zoom,scale);
}
int main(void) {
    sb_view *v=sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,80));
    sb_script_realm *realm=NULL; sb_script_result result={0};
    assert(sb_script_dom_create(v,script,strlen(script),NULL,&realm,&result)==SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all(v,0);
    stage(realm,"keep"); check(v,0,1,1); assert(sb_script_dom_flush(realm)==SB_SCRIPT_OK); all(v,1);
    stage(realm,"change"); check(v,1,1,1); assert(sb_script_dom_flush(realm)==SB_SCRIPT_OK); all(v,2);
    stage(realm,"reset"); check(v,2,1,1); assert(sb_script_dom_flush(realm)==SB_SCRIPT_OK); all(v,3);
    stage(realm,"restore"); check(v,3,1,1); assert(sb_script_dom_flush(realm)==SB_SCRIPT_OK); all(v,0);
    stage(realm,"range"); check(v,0,1,1); assert(sb_script_dom_flush(realm)==SB_SCRIPT_OK); all(v,4);
    stage(realm,"clearRange"); check(v,4,1,1); assert(sb_script_dom_flush(realm)==SB_SCRIPT_OK); all(v,0);
    assert(sb_script_realm_destroy(realm)==SB_SCRIPT_OK); sb_view_destroy(v); return 0;
}
