#include <srvr_browser/site.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define PAGE "css/css-grid/layout-algorithm/grid-spanning-item-with-paddings-auto-columns-001"
enum { WIDTH = 128, HEIGHT = 100 };

/* Serve both unmodified pages and their root-relative stylesheet from the
 * pinned checkout. No sockets, CSS injection or URL rewriting. */
static void render(const char *root, const char *page, int scale, uint32_t *pixels) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view);
    sb_site *site = sb_site_create_loopback(view, 8443);
    assert(site && sb_site_open(site, page, 0) == 1);
    for (int i = 0; i < 2; ++i) {
        sb_request r;
        assert(sb_site_next(site, &r) == 1);
        assert(r.kind == (i ? SB_STYLESHEET : SB_HTML));
        assert(!strcmp(r.path, i ? "css/support/grid.css" : page));
        char path[4096], bytes[16384];
        int len = snprintf(path, sizeof path, "%s/%s", root, r.path);
        assert(len > 0 && (size_t)len < sizeof path);
        FILE *f = fopen(path, "rb");
        assert(f);
        size_t n = fread(bytes, 1, sizeof bytes, f);
        assert(n && feof(f) && !ferror(f));
        fclose(f);
        assert(sb_site_respond(site, &r, 200, i ? "text/css" : "text/html", NULL, bytes, n) == 1 - i);
    }
    assert(!sb_view_layout(view, WIDTH));
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH, HEIGHT, WIDTH * scale, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,WIDTH,HEIGHT}, 0));
    sb_site_destroy(site);
    sb_view_destroy(view);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    static uint32_t actual[WIDTH * HEIGHT * 4], ref[WIDTH * HEIGHT * 4];
    int differences = 0;
    for (int scale = 1; scale <= 2; ++scale) {
        render(argv[1], PAGE ".html", scale, actual);
        render(argv[1], PAGE "-ref.html", scale, ref);
        for (int y = 0; y < HEIGHT * scale; ++y) {
            for (int x = 0; x < WIDTH * scale; ++x) {
                int i = y * WIDTH * scale + x;
                uint32_t expected = x >= 100 * scale || y >= 80 * scale ? 0xffffff :
                                    y < 60 * scale ? 0x808080 : x < 50 * scale ? 0x0000ff : 0x800080;
                assert(ref[i] == expected);
                differences += ref[i] != actual[i];
            }
        }
    }
    printf("WPT grid spanning padding: %d different pixels across 1x and 2x\n", differences);
    return differences != 0;
}
