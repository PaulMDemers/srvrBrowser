#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const sb_command *box(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *cmd = &v->layout.commands[i];
        if (cmd->op != SB_PUSH_CLIP) continue;
        const char *name = v->doc.nodes[cmd->node].id;
        if (name && !strcmp(name, id)) return cmd;
    }
    assert(!"missing box");
    return NULL;
}

static void sizes(void) {
    const char html[] =
        "<style>body{margin:0}main{height:240px}div{background:green;width:10px;height:17px}"
        "#a{height:calc(100% - 32px)}#b{height:calc(4px + 50%)}#c{height:calc(150px - 50%)}"
        "#d{height:calc(25% - 80px)}#e{min-height:calc(50% - 20px)}"
        "#f{height:100%;max-height:calc(100% - 15px)}"
        "#g{height:calc(100%-32px)}#h{--pad:8px;height:calc(100% - var(--pad))}"
        "#i{box-sizing:border-box;padding:4px 0;border:2px solid red;height:calc(50% + 10px)}"
        "section div{height:calc(0% + 11px)}section p{margin:0;height:25px}"
        "</style><main><div id=a></div><div id=b></div><div id=c></div><div id=d></div>"
        "<div id=e></div><div id=f></div><div id=g></div><div id=h></div><div id=i></div></main>"
        "<section><div id=j><p></p></div><div id=k style='height:calc(50% - 50%)'><p></p></div>"
        "<div id=l style='height:calc(50% - 1px)'><p></p></div>"
        "<div id=m style='height:calc(12px - 1px)'><p></p></div></section>";
    /* Every percentage in the auto-height section depends on an indefinite
     * basis. The 130px border box has a 118px content area. */
    const int heights[] = {208,124,30,0,100,225,17,232,118,25,25,25,11};
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, 320 * z));
        for (size_t i = 0; i < sizeof heights / sizeof *heights; ++i) {
            char id[] = {(char)('a' + i), 0};
            assert(box(v, id)->h == heights[i] * z);
        }
    }
    sb_view_destroy(v);
}

static void edges(void) {
    const char html[] =
        "<style>body{margin:0}main{position:relative;height:103px;width:20px}"
        "div{height:calc(50% - 2px);background:green}"
        "#end{position:absolute;bottom:0;left:0;width:20px}</style>"
        "<main><div id=start></div><div id=end></div></main>"
        "<main style='display:flex;flex-direction:column'><div id=first></div><div id=last></div></main>"
        "<main style='display:grid;grid-template-columns:20px;grid-template-rows:103px'><div id=item></div></main>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, 320 * z));
        int first = (99 * z + 1) / 2, last = 99 * z - first;
        assert(box(v, "start")->h == first && box(v, "item")->h == first);
        assert(box(v, "end")->h == last && box(v, "end")->y == 103 * z - last);
        assert(box(v, "first")->h == first && box(v, "last")->h == last);
        assert(box(v, "last")->y == 103 * z + first);
    }
    sb_view_destroy(v);
}

static void paint(void) {
    const char html[] =
        "<style>body{margin:0;background:white}#container{height:48px}#container.small{height:28px}"
        "a{display:block;background:green;width:16px;height:calc(100% - 8px)}</style>"
        "<div id=container><a href=go></a></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 20));
    uint32_t pixels[20 * 48 * 16];
    size_t node = box(v, "container")->node;
    for (int phase = 0; phase < 3; ++phase) {
        if (phase) assert(!sb_document_update(v, node, phase == 1 ? "small" : "", NULL));
        for (int z = 1; z <= 2; ++z) {
            int w = 20 * z, h = 48 * z, bottom = (phase == 1 ? 20 : 40) * z;
            assert(!sb_view_set_zoom(v, 100 * z) && !sb_view_layout(v, w));
            assert(sb_view_link_at(v, 2, bottom - 1) && !sb_view_link_at(v, 2, bottom));
            for (int d = 1; d <= 2; ++d) {
                struct desk_canvas canvas;
                assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, w * d, d));
                assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
                for (int y = 0; y < h * d; ++y)
                    for (int x = 0; x < w * d; ++x)
                        assert(pixels[y * w * d + x] ==
                               (x < 16 * z * d && y < bottom * d ? 0x008000 : 0xffffff));
            }
        }
    }
    sb_view_destroy(v);
}

int main(void) {
    sizes();
    edges();
    paint();
    puts("calc heights passed");
    return 0;
}
