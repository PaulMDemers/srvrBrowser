#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <srvr_browser/srvrui.h>

static sb_view *load(const char *html) {
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 60));
    return v;
}
static void compare(unsigned density) {
    const char *actual = "<div style='width:30px;height:20px;overflow:hidden;margin-left:10px'>"
        "<div style='height:20px;margin-left:-8px;background:red'>"
        "<a href='#target'>Hello</a></div></div>";
    const char *reference = "<div style='width:30px;height:20px;overflow:hidden;margin-left:10px'>"
        "<div style='height:20px;width:38px;position:relative;left:-8px;background:red'>"
        "<a href='#target'>Hello</a></div></div>";
    sb_view *a = load(actual), *b = load(reference);
    enum { W = 60, H = 30 };
    int stride = W * (int)density + 5, rows = H * (int)density;
    size_t count = (size_t)stride * rows;
    uint32_t *p = malloc(count * sizeof *p), *q = malloc(count * sizeof *q);
    assert(p && q);
    memset(p, 0xaa, count * sizeof *p);
    memset(q, 0xaa, count * sizeof *q);
    struct desk_canvas ca, cb;
    struct desk_rect frame = {0, 0, W, H};
    assert(!desk_canvas_init_scaled(&ca, p, W, H, stride, density));
    assert(!desk_canvas_init_scaled(&cb, q, W, H, stride, density));
    desk_clip(&ca, (struct desk_rect){5, 2, 40, 20});
    desk_clip(&cb, (struct desk_rect){5, 2, 40, 20});
    assert(!sb_srvrui_paint(a, &ca, frame, 0) && !sb_srvrui_paint(b, &cb, frame, 0));
    assert(!memcmp(p, q, count * sizeof *p));
    int ink = 0;
    for (int y = 2 * (int)density; y < 20 * (int)density; ++y)
        for (int x = 10 * (int)density; x < 40 * (int)density; ++x)
            if (p[(size_t)y * stride + x] != 0xff0000 &&
                p[(size_t)y * stride + x] != 0xffffff) ++ink;
    assert(ink > 0);
    for (int y = 0; y < rows; ++y)
        for (int x = W * (int)density; x < stride; ++x)
            assert(p[(size_t)y * stride + x] == 0xaaaaaaaa);
    assert(!sb_view_link_at(a, 9, 5));
    assert(sb_view_link_at(a, 10, 5));
    assert(!sb_view_link_at(a, 40, 5));
    free(p);
    free(q);
    sb_view_destroy(a);
    sb_view_destroy(b);
}
static void overlap(void) {
    sb_view *v = load("<div style='height:20px;background:red'></div>"
        "<div style='margin-top:-10px'><a href='#target'>Hello</a></div>");
    assert(!sb_view_link_at(v, 2, 5));
    assert(sb_view_link_at(v, 2, 12));
    sb_view_destroy(v);
}
int main(void) {
    compare(1);
    compare(2);
    overlap();
    puts("negative margin paint and links passed");
    return 0;
}
