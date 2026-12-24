#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const sb_command *clip(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *cmd = &view->layout.commands[i];
        if (cmd->op != SB_PUSH_CLIP) continue;
        const char *name = view->doc.nodes[cmd->node].id;
        if (name && !strcmp(name, id)) return cmd;
    }
    assert(!"missing clip");
    return NULL;
}

static void sizes(void) {
    const char html[] =
        "<style>body{margin:0}main{width:240px}div{background:green;height:10px;width:17px}"
        "#a{width:calc(100% - 32px)}#b{width:CALC(4px + 50%)}#c{width:calc(150px - 50%)}"
        "#d{width:calc(25% - 80px)}#e{min-width:calc(50% - 20px)}"
        "#f{width:100%;max-width:calc(100% - 15px)}"
        "#g{width:calc(100%-32px)}#h{--pad:8px;width:calc(100% - var(--pad))}"
        "#i{box-sizing:border-box;padding:0 4px;border:2px solid red;width:calc(50% + 10px)}"
        "#j{width:calc(37.5% + 4px)}#k{width:calc(40px - 18px)}"
        "#l{width:calc(50% +3px)}#m{width:calc(50% - 3)}#n{width:calc(1px - 10px)}"
        "#o{width:calc(40% + 10%)}#p{width:calc(1px + 9999999999999px)}"
        "#q{width:calc(50% + 1px) junk}#r{width:calc(50% - 4px);width:20px}"
        "#s{width:calc(0px + 0%)}#t{width:calc(5px + 100% )!important;width:1px}"
        "</style><main><div id=a></div><div id=b></div><div id=c></div><div id=d></div>"
        "<div id=e></div><div id=f></div><div id=g></div><div id=h></div><div id=i></div>"
        "<div id=j></div><div id=k></div><div id=l></div><div id=m></div><div id=n></div>"
        "<div id=o></div><div id=p></div><div id=q></div><div id=r></div><div id=s></div>"
        "<div id=t></div></main>";
    /* The clip excludes padding and borders. The ninth border box is 130px. */
    const int expected[] = {208,124,30,0,100,225,17,232,118,94,22,17,17,0,120,17,17,20,0,245};
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, 100 * z) && !sb_view_layout(v, 320 * z));
        for (size_t i = 0; i < sizeof expected / sizeof *expected; ++i) {
            char id[] = {(char)('a' + i), 0};
            const sb_command *box = clip(v, id);
            if (box->w != expected[i] * z)
                fprintf(stderr, "%s: got %d, expected %d\n", id, box->w, expected[i] * z);
            assert(box->w == expected[i] * z);
        }
    }
    sb_view_destroy(v);
}

static void edges(void) {
    const char html[] =
        "<style>body{margin:0}main{width:103px;height:10px;position:relative}"
        "div{width:calc(50% - 2px);height:10px;background:green}"
        "#end{position:absolute;right:0;top:0}</style>"
        "<main><div id=start></div><div id=end></div></main>"
        "<main style='display:flex'><div id=left></div><div id=right></div></main>"
        "<main style='display:grid;grid-template-columns:103px'><div id=item></div></main>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, 100 * z) && !sb_view_layout(v, 320 * z));
        int first = (99 * z + 1) / 2, last = 99 * z - first;
        assert(clip(v, "start")->w == first && clip(v, "item")->w == first);
        assert(clip(v, "end")->w == last && clip(v, "end")->x == 103 * z - last);
        assert(clip(v, "left")->w == first && clip(v, "right")->w == last);
        assert(clip(v, "right")->x == first);
    }
    sb_view_destroy(v);
}

static void paint(void) {
    const char html[] =
        "<style>body{margin:0;background:white}#card{--pad:8px;width:calc(100% - var(--pad));"
        "height:10px;background:green}#card.small{--pad:20px}</style><div id=card></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 120));
    size_t node = clip(v, "card")->node;
    uint32_t pixels[120 * 12 * 16];
    for (int phase = 0; phase < 3; ++phase) {
        if (phase) assert(!sb_document_update(v, node, phase == 1 ? "small" : "", NULL));
        for (int z = 1; z <= 2; ++z) for (int density = 1; density <= 2; ++density) {
            int w = (phase == 1 ? 80 : 120) * z, h = 12 * z;
            int right = w - (phase == 1 ? 20 : 8) * z;
            assert(!sb_view_set_zoom(v, z * 100) && !sb_view_layout(v, w));
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, w * density, density));
            assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
            for (int y = 0; y < h * density; ++y)
                for (int x = 0; x < w * density; ++x)
                    assert(pixels[y * w * density + x] ==
                           (x < right * density && y < 10 * z * density ? 0x008000 : 0xffffff));
        }
    }
    sb_view_destroy(v);
}

int main(void) {
    sizes();
    edges();
    paint();
    puts("calc widths passed");
    return 0;
}
