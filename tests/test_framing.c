#include "reading_benchmark.h"
#include <srvr_browser/site.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void load(sb_site *site, const char *root, const char *page, int expected_images) {
    int status = sb_site_open(site, page, 0);
    int images = 0;
    while (status == 1) {
        sb_request r;
        assert(sb_site_next(site, &r));
        if (r.kind == SB_BITMAP) {
            assert(!strcmp(r.path, "assets/landscape.bmp"));
            ++images;
        } else assert(r.kind == SB_HTML && !strcmp(r.path, page));
        char path[4096];
        unsigned char bytes[65536];
        int n = snprintf(path, sizeof(path), "%s/%s", root, r.path);
        assert(n > 0 && (size_t)n < sizeof(path));
        FILE *fp = fopen(path, "rb");
        assert(fp);
        size_t count = fread(bytes, 1, sizeof(bytes), fp);
        assert(count && feof(fp) && !ferror(fp));
        fclose(fp);
        status = sb_site_complete(site, &r, bytes, count);
    }
    assert(!status && images == expected_images && !*sb_site_message(site));
}

static int check_ridge(sb_view *v, int width, int zoom, int verbose) {
    assert(!sb_view_layout(v, width) && !sb_view_set_zoom(v, zoom));
    const sb_command *button = NULL, *caption_end = NULL, *image = NULL;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT) {
            assert(!c->fully_clipped && c->x >= 0 && c->w <= width - c->x);
            if (!strcmp(c->text, "loop")) caption_end = c;
        }
        if (c->op == SB_FILL && c->color == 0xffda95) button = c;
        if (c->op == SB_IMAGE) image = c;
    }
    assert(button && caption_end && image && button->link && image->link);
    int stacked = width * 100 <= 240 * zoom;
    int gap = stacked ? caption_end->y - (button->y + button->h)
                      : button->x - (caption_end->x + caption_end->w);
    if (verbose)
        printf("ridge %d at %d%%: page=%d, %s gap=%d\n",
               width, zoom, sb_view_height(v), stacked ? "vertical" : "horizontal", gap);
    assert(gap > 0 && button->x >= image->x && button->x + button->w <= image->x + image->w);
    assert(button->y >= image->y && button->y + button->h <= image->y + image->h);
    assert(sb_view_link_at(v, button->x, button->y) == button->link);
    assert(!sb_view_link_at(v, caption_end->x, caption_end->y));
    assert(sb_view_find(v, "Route\n4.2 km loop", 0));
    assert((strstr(sb_view_text(v), "PLATE 04") == NULL) == stacked);
    return gap;
}

static void sweep_widths(sb_view *v) {
    static const int levels[] = {50, 67, 75, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300};
    for (size_t i = 0; i < sizeof(levels) / sizeof(levels[0]); ++i) {
        int minimum = INT_MAX;
        for (int w = 320; w <= 800; ++w) {
            int gap = check_ridge(v, w, levels[i], 0);
            if (gap < minimum) minimum = gap;
        }
        printf("ridge sweep 320..800 at %d%%: minimum gap=%d\n", levels[i], minimum);
    }
}

static void check(sb_view *v, int width, int x, int w, int h) {
    assert(!sb_view_layout(v, width));
    const sb_command *images[4];
    int count = 0;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT) assert(!c->fully_clipped);
        if (c->op != SB_IMAGE) continue;
        assert(count < 4 && c->x == x && c->w == w);
        assert(c->h == (count == 0 || count == 3 ? h : 160));
        images[count++] = c;
    }
    assert(count == 4);
    const sb_command *full = images[0], *fit = images[1], *crop = images[2], *strip = images[3];
    assert(full->link && sb_view_link_at(v, x, full->y) == full->link);
    assert(sb_view_fragment_y(v, "#crop") == crop->y);
    assert(strip->link && sb_view_link_at(v, x, strip->y + 55) == strip->link);
    assert(!sb_view_link_at(v, x, strip->y + 56));
    assert(sb_view_find(v, "strip of sky", 0) && sb_view_selection_y(v) == strip->y + 66);
    assert(!strstr(sb_view_text(v), "Amber sun"));
    /* Paint only a 160px-tall slice, moving its origin through the document. */
    struct desk_canvas canvas;
    uint32_t *p = malloc((size_t)width * 160 * sizeof(*p));
    assert(p && !desk_canvas_init(&canvas, p, width, 160, width));
    struct desk_rect frame = {0, 0, width, 160};
    assert(!sb_srvrui_paint(v, &canvas, frame, fit->y));
    assert(p[x] == 0x193f37);
    assert(p[x + w / 2] == (w > 400 ? 0xdce8d9 : 0x193f37));
    assert(p[width * 80 + x] == (w > 400 ? 0x193f37 : 0xa7bb94));
    assert(!sb_srvrui_paint(v, &canvas, frame, crop->y));
    assert(p[x] == 0xdce8d9 && p[x + w - 1] == 0xdce8d9);
    assert(!sb_srvrui_paint(v, &canvas, frame, strip->y));
    assert(p[x] == 0xdce8d9 && p[width * 56 + x] == 0xfaf7ef);
    free(p);
    printf("frame %d: print %dx%d at %d, strip y=%d, page=%d\n",
           width, w, h, x, strip->y, sb_view_height(v));
}

int main(int argc, char **argv) {
    int benchmark = argc == 3 && !strcmp(argv[2], "--benchmark");
    int sweep = argc == 3 && !strcmp(argv[2], "--sweep");
    assert(argc == 2 || benchmark || sweep);
    sb_view *v = sb_srvrui_create(NULL);
    sb_site *site = sb_site_create(v);
    assert(site);
    load(site, argv[1], "framing.html", 4);
    check(v, 800, 130, 540, 220);
    int wide = sb_view_height(v);
    check(v, 320, 18, 284, 116);
    check(v, 550, 18, 514, 209);
    check(v, 800, 130, 540, 220);
    assert(sb_view_height(v) == wide && v->parses == 1);
    assert(!sb_view_select(v, 0, 0));
    if (benchmark) benchmark_reading_page(v);
    sb_site_destroy(site);
    sb_view_destroy(v);
    v = sb_srvrui_create(NULL);
    site = sb_site_create(v);
    assert(site);
    load(site, argv[1], "ridge.html", 1);
    static const int sizes[][2] = {{320, 100}, {320, 125}, {320, 150}, {361, 150},
                                   {360, 150}, {320, 175}, {320, 200}, {320, 250},
                                   {320, 300}, {550, 100}, {800, 100}};
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i)
        check_ridge(v, sizes[i][0], sizes[i][1], 1);
    if (sweep) sweep_widths(v);
    assert(v->parses == 1 && !sb_view_select(v, 0, 0));
    if (benchmark) benchmark_reading_page(v);
    sb_site_destroy(site);
    sb_view_destroy(v);
    return 0;
}
