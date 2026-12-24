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

int main(void) {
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
    puts("empty inline-block sizing, wrapping and hit geometry passed");
}
