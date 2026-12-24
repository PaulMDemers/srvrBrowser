#include "core/internal.h"
#include <srvr_browser/site.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Opaque 2x1 green BMP. */
static const unsigned char bitmap[62] = {
    'B','M',62, [10]=54, [14]=40, [18]=2, [22]=1, [26]=1, [28]=24,
    [34]=8, [55]=255, [58]=255
};

static int check(const char *container, const char *image, int box, int w, int h, int left) {
    char html[640];
    int len = snprintf(html, sizeof html,
        "<!doctype html><style>body{margin:0;background:white;line-height:0}</style>"
        "<div style='display:grid;height:100px;grid-template-rows:50px;background:blue;%s'>"
        "<a href=ok style='height:100%%'><img src='green.bmp' style='height:100%%;%s'></a></div>",
        container, image);
    assert(len > 0 && (size_t)len < sizeof html);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v);
    sb_site *site = sb_site_create(v);
    sb_request request;
    assert(site && sb_site_open(site, "grid.html", 0) == 1);
    assert(sb_site_next(site, &request) == 1 && request.kind == SB_HTML);
    assert(sb_site_complete(site, &request, html, (size_t)len) == 1);
    assert(sb_site_next(site, &request) == 1 && request.kind == SB_BITMAP);
    assert(sb_site_complete(site, &request, bitmap, sizeof bitmap) == 0);
    int failed = 0;
    for (int z = 1; z <= 2; ++z) for (int d = 1; d <= 2; ++d) {
        int scale = z*d, stride = 120*scale;
        assert(!sb_view_set_zoom(v, 100*z) && !sb_view_layout(v, 120*z));
        uint32_t pixels[480*400];
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, 120*z, 100*z, stride, d));
        assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
        for (int y = 0; y < 100*scale && !failed; ++y) for (int x = 0; x < stride; ++x) {
            int px = x/scale, py = y/scale;
            int green = px >= left && px < left + w && py < h;
            uint32_t expected = green ? 0x00ff00 : px < box ? 0x0000ff : 0xffffff;
            if (pixels[y*stride+x] != expected) {
                fprintf(stderr, "%s, %s z%d d%d (%d,%d) %06x expected %06x\n",
                        container, image, z, d, x, y, pixels[y*stride+x], expected);
                failed = 1;
                break;
            }
        }
        if (!failed) {
            size_t link = sb_view_link_at(v, left*z, 0);
            assert(link && !strcmp(sb_view_link_href(v, link), "ok"));
            assert(sb_view_link_at(v, (left+w)*z-1, h*z-1) == link);
            assert(!sb_view_link_at(v, box*z, 0));
        }
    }
    sb_site_destroy(site);
    sb_view_destroy(v);
    return failed;
}

int main(void) {
    const char *grids[] = {"width:min-content", "width:max-content", "width:fit-content",
                           "display:inline-grid", "float:left"};
    int failures = 0;
    for (size_t i = 0; i < sizeof grids / sizeof grids[0]; ++i) {
        failures += check(grids[i], "", 100, 100, 50, 0);
        failures += check(grids[i], "display:block", 100, 100, 50, 0);
        failures += check(grids[i], "aspect-ratio:1", 50, 50, 50, 0);
        failures += check(grids[i], "max-width:60px", 60, 60, 50, 0);
        failures += check(grids[i], "height:50%", 50, 50, 25, 0);
        failures += check(grids[i], "margin:0 2px;padding:0 3px", 110, 100, 50, 5);
    }
    printf("grid image ratio failures: %d of 30\n", failures);
    return failures != 0;
}
