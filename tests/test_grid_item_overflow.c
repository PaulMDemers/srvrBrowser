#include <srvr_browser/srvrui.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int run_case(int mode, int zoom, int density) {
    const int parent_width[] = {100, 100, 100, 75, 100, 100};
    const int link_width[] = {100, 50, 50, 75, 50, 100};
    const char *item_overflow[] = {"", "overflow:hidden;", "overflow:clip;", "", "", "overflow:visible;"};
    char html[1024];
    int length = snprintf(html, sizeof html,
        "<!doctype html><style>body{margin:0;background:white}"
        "#g{display:grid;grid-template-columns:50px 50px;grid-template-rows:50px;"
        "width:%dpx;height:50px;background:red;%s}"
        ".item{grid-column:1;grid-row:1;width:50px;height:50px;background:green;%s}"
        "a{display:block;width:200%%;height:10px;background:blue}"
        ".next{grid-column:2;grid-row:1;width:50px;height:50px;background:yellow}"
        "</style><div id=g><div class=item><a href=target></a></div>%s</div>",
        parent_width[mode], mode == 3 ? "overflow:hidden;" : "", item_overflow[mode],
        mode == 4 ? "<div class=next></div>" : "");
    if (length < 0 || (size_t)length >= sizeof html) return 1;
    sb_view *view = sb_srvrui_create(NULL);
    if (!view || sb_view_load_html(view, html, (size_t)length) ||
        sb_view_set_zoom(view, zoom * 100) || sb_view_layout(view, 120 * zoom)) {
        if (view) sb_view_destroy(view);
        return 1;
    }
    int width = 120 * zoom, height = 55 * zoom, stride = width * density + 3;
    size_t count = (size_t)stride * height * density;
    uint32_t *pixels = malloc(count * sizeof *pixels);
    if (!pixels) { sb_view_destroy(view); return 1; }
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    if (desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density) ||
        sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0)) {
        free(pixels); sb_view_destroy(view); return 1;
    }
    size_t errors = 0;
    for (int y = 0; y < height * density; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / density / zoom, dy = y / density / zoom;
        int linked = dx < link_width[mode] && dy < 10;
        int sibling = mode == 4 && dx >= 50 && dx < 100 && dy < 50;
        uint32_t expected = x >= width * density ? 0xaaaaaaaa : linked ? 0x0000ff :
            sibling ? 0xffff00 : dx < 50 && dy < 50 ? 0x008000 :
            dx < parent_width[mode] && dy < 50 ? 0xff0000 : 0xffffff;
        if (pixels[(size_t)y * stride + x] != expected) ++errors;
        if (density == 1 && x < width) {
            size_t hit = sb_view_link_at(view, x, y);
            if (linked ? (!hit || strcmp(sb_view_link_href(view, hit), "target")) : hit != 0) ++errors;
        }
    }
    printf("grid-item-overflow mode=%d zoom=%d density=%d %s errors=%zu\n",
           mode, zoom, density, errors ? "FAIL" : "PASS", errors);
    free(pixels); sb_view_destroy(view); return errors != 0;
}

int main(void) {
    int failures = 0;
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int density = 1; density <= 2; ++density)
            for (int mode = 0; mode < 6; ++mode) failures += run_case(mode, zoom, density);
    return failures ? 1 : 0;
}
