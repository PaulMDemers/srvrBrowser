#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Compare the full parent background, first child and following block.
 * The last two can have the right y even when the parent starts too high. */
static void frame(sb_view *v, int z, int d, int start, int child, int border) {
    int w = 120 * z, h = 120 * z, stride = w * d;
    uint32_t *pixels = calloc((size_t)stride * h * d, sizeof *pixels);
    struct desk_canvas canvas;
    assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, w, h, stride, d));
    assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
    int end = child + 30;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        int row = y / z, col = x / z;
        uint32_t color = 0xffffff;
        if (row >= start && row < end && col < 100)
            color = row < start + border ? 0x0000ff : 0xff0000;
        if (row >= child && row < child + 20 && col < 60) color = 0x008000;
        if (row >= end && row < end + 4 && col < 100) color = 0x000000;
        for (int dy = 0; dy < d; ++dy) for (int dx = 0; dx < d; ++dx)
            assert(pixels[(y*d+dy)*stride+x*d+dx] == color);
        size_t hit = sb_view_link_at(v, x, y);
        if (color == 0x008000) assert(hit && !strcmp(sb_view_link_href(v, hit), "target"));
        else assert(!hit);
    }
    free(pixels);
}

static void check(int z, int d, int parent, int margin, const char *rule,
                  int y, int child, int border) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:white}main{padding-top:40px}"
        "#box{width:100px;margin-top:%dpx;padding-bottom:10px;background:red;%s}"
        "#box.split{overflow:hidden}a{display:block;width:60px;height:20px;"
        "margin-block-start:%dpx;background:green}"
        "footer{width:100px;height:4px;background:black}</style>"
        "<main><div id=box> \n<span style='display:none'>x</span>"
        "<a href=target></a></div><footer></footer></main>", parent, rule, margin);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    assert(!sb_view_set_zoom(v, z*100) && !sb_view_layout(v, 120*z));
    frame(v, z, d, y, child, border);
    if (parent == 10 && margin == 20 && !*rule) {
        size_t box = 0;
        while (box < v->doc.count && strcmp(v->doc.nodes[box].id, "box")) ++box;
        assert(box < v->doc.count);
        assert(!sb_document_update(v, box, "split", NULL));
        frame(v, z, d, 50, 70, 0);
        sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
        v->style_budget = &budget;
        assert(sb_document_update(v, box, "", NULL));
        v->style_budget = NULL;
        frame(v, z, d, 50, 70, 0);
        assert(!sb_document_update(v, box, "", NULL));
        frame(v, z, d, y, child, border);
    }
    sb_view_destroy(v);
}

/* Three adjoining margins must keep the largest positive and most
 * negative values. The percentage resolves against the inner 80px box. */
static void nested(int z, int d) {
    const char html[] = "<style>body{margin:0;background:white}main{padding-top:40px}"
        "section{margin-top:10px;background:red;width:100px;padding-bottom:10px}"
        "div{width:80px;margin-top:-6px}"
        "a{display:block;width:60px;height:20px;margin-top:25%;background:green}"
        "footer{width:100px;height:4px;background:black}</style>"
        "<main><section><span> </span><div style='clear:left'><a href=target></a></div></section><footer></footer></main>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    assert(!sb_view_set_zoom(v, z*100) && !sb_view_layout(v, 120*z));
    frame(v, z, d, 54, 54, 0);
    sb_view_destroy(v);
}

static void ratio_chain(void) {
    const char html[] = "<style>body{margin:0}main{padding-top:40px}"
        "section{width:100px;margin-top:10px;background:red}"
        "div{width:80px;aspect-ratio:1/1;margin-top:-6px;background:blue}"
        "a{display:block;width:60px;height:20px;margin-top:20px;background:green}</style>"
        "<main><section><div><a href=target></a></div></section></main>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 120));
    int boxes = 0;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *cmd = &v->layout.commands[i];
        if (cmd->op != SB_FILL) continue;
        assert(cmd->y == 54);
        ++boxes;
    }
    assert(boxes == 3 && !sb_view_link_at(v, 2, 53) && sb_view_link_at(v, 2, 54));
    sb_view_destroy(v);
}

int main(void) {
    ratio_chain();
    for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
        check(z, d, 10, 20, "", 60, 60, 0);
        check(z, d, 10, 0, "", 50, 50, 0);
        check(z, d, 0, 20, "", 60, 60, 0);
        check(z, d, 10, -20, "", 30, 30, 0);
        check(z, d, -10, -20, "", 20, 20, 0);
        check(z, d, 10, 20, "border-top:4px solid blue", 50, 74, 4);
        check(z, d, 10, 20, "padding-top:4px", 50, 74, 0);
        check(z, d, 10, 20, "overflow:hidden", 50, 70, 0);
        check(z, d, 10, 20, "display:flow-root", 50, 70, 0);
        nested(z, d);
    }
    puts("parent and first-child margins, paint, rollback and links passed");
    return 0;
}
