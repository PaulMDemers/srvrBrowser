#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *load(const char *html, int zoom) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    if (zoom != 100) assert(!sb_view_set_zoom(v, zoom));
    assert(!sb_view_layout(v, 100));
    return v;
}
static const sb_command *fill(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            for (size_t j = 0; j < v->layout.count; ++j)
                if (v->layout.commands[j].node == i && v->layout.commands[j].op == SB_FILL)
                    return &v->layout.commands[j];
    assert(!"missing fill");
    return NULL;
}
static void blocks(void) {
    const char *html = "<div id=a style='height:20px;margin-bottom:-5px;background:red'></div>"
        "<div id=b style='height:10px;background:red'></div>"
        "<div id=c style='height:5px;margin-top:-30px;background:red'></div>";
    sb_view *v = load(html, 100);
    assert(fill(v, "a")->y == 0 && fill(v, "b")->y == 15 && fill(v, "c")->y == -5);
    sb_view_destroy(v);
    v = load("<div id=a style='height:8px;margin-left:-1px;margin-right:-5px;background:red'></div>"
             "<div id=b style='width:20px;height:8px;margin-left:auto;margin-right:auto;background:red'></div>", 100);
    assert(fill(v, "a")->x == -1 && fill(v, "a")->w == 106);
    assert(fill(v, "b")->x == 40 && fill(v, "b")->w == 20);
    sb_view_destroy(v);
    v = load("<div id=a style='width:10px;height:10px;margin-left:-32767px;"
             "margin-top:-32767px;background:red'></div>", 100);
    assert(fill(v, "a")->x == -32767 && fill(v, "a")->y == -32767);
    sb_view_destroy(v);
}
static void flex(int zoom) {
    sb_view *v = load("<div style='display:flex;width:80px;height:10px'>"
        "<div id=a style='flex:0 0 30px;margin-right:-10px;background:red'></div>"
        "<div id=b style='flex:0 0 30px;margin-left:-1px;background:red'></div></div>", zoom);
    int factor = zoom / 100;
    assert(fill(v, "a")->x == 0 && fill(v, "a")->w == 30 * factor);
    assert(fill(v, "b")->x == 19 * factor && fill(v, "b")->w == 30 * factor);
    sb_view_destroy(v);
    v = load("<div style='display:flex;flex-direction:column;width:20px;height:60px'>"
        "<div id=a style='flex:0 0 20px;margin-bottom:-5px;background:red'></div>"
        "<div id=b style='flex:0 0 20px;background:red'></div></div>", zoom);
    assert(fill(v, "a")->y == 0 && fill(v, "b")->y == 15 * factor);
    sb_view_destroy(v);
}
static void grid(void) {
    sb_view *v = load("<div style='display:grid;width:80px;grid-template-columns:40px 40px'>"
        "<div id=a style='width:10px;height:10px;margin-left:-5px;background:red'></div>"
        "<div id=b style='width:10px;height:10px;background:red'></div></div>", 100);
    assert(fill(v, "a")->x == -5 && fill(v, "b")->x == 40);
    sb_view_destroy(v);
}
int main(void) {
    blocks();
    flex(100);
    flex(200);
    grid();
    puts("negative margin geometry passed");
    return 0;
}
