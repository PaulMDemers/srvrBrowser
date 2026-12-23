#include "core/internal.h"
#include <srvr_browser/site.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "reading_benchmark.h"
#include "reading_sweep.h"

static void open_page(sb_site *site, const char *root, const char *page) {
    int state = sb_site_open(site, page, 0);
    for (int i = 0; i < 2; ++i) {
        sb_request r;
        assert(state == 1 && sb_site_next(site, &r));
        assert(!strcmp(r.path, i ? "reading.css" : page));
        char path[4096], buf[8192];
        int n = snprintf(path, sizeof(path), "%s/%s", root, r.path);
        assert(n > 0 && (size_t)n < sizeof(path));
        FILE *fp = fopen(path, "rb");
        assert(fp);
        size_t length = fread(buf, 1, sizeof(buf), fp);
        assert(feof(fp) && !ferror(fp) && length);
        fclose(fp);
        state = sb_site_complete(site, &r, buf, length);
    }
    assert(!state && !*sb_site_message(site));
}

/* Every text run in these documents should fit without clipping. */
static void check_page(sb_view *v, int width, int page) {
    int left[130] = {0}, right[130] = {width};
    int depth = 0, links = 0, heading = 0, stations = 0, items = 0, log_lines = 0;
    int column = width - 24 > 620 ? 620 : width - 24;
    int edge = (width - column + 1) / 2;
    const sb_command *first_station = NULL;
    const sb_command *entries[4];
    int cells = 0;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_POP_CLIP) {
            assert(depth > 0);
            --depth;
        } else if (c->op == SB_PUSH_CLIP) {
            const sb_node *node = &v->doc.nodes[c->node];
            assert(c->x >= left[depth] && c->x + c->w <= right[depth]);
            assert(++depth < 130);
            left[depth] = c->x;
            right[depth] = c->x + c->w;
            if (!strcmp(node->tag, "main")) {
                assert(c->x == edge + 17 && c->w == column - 34);
                ++heading;
            } else if (!strcmp(node->classes, "station")) {
                if (width < 600) {
                    /* The centered 94% border box spans 3%..97% of the
                     * main content box. Snap each edge independently,
                     * then remove its 2px border and 10px padding. */
                    int inner = column - 34, origin = edge + 17;
                    int near = origin + (3 * inner + 50) / 100 + 12;
                    int far = origin + (97 * inner + 50) / 100 - 12;
                    assert(c->x == near && c->x + c->w == far);
                    if (first_station)
                        assert(c->x == first_station->x && c->y > first_station->y + first_station->h);
                } else {
                    int free_width = column - 34 - 14 - 2 * 24;
                    assert(abs(2 * c->w - free_width) <= 1);
                    if (!first_station) assert(c->x == edge + 17 + 12);
                    else {
                        assert(c->x == first_station->x + first_station->w + 24 + 14);
                        assert(c->x + c->w + 12 == edge + column - 17);
                        assert(c->y == first_station->y && c->h == first_station->h);
                    }
                }
                if (!first_station) first_station = c;
                ++stations;
            } else if (!strcmp(node->tag, "li")) ++items;
        } else if (c->op == SB_FILL && page == 3 &&
                   !strncmp(v->doc.nodes[c->node].classes, "entry", 5)) {
            assert(cells < 4 && c->h > 28);
            entries[cells++] = c;
        } else if (c->op == SB_TEXT) {
            assert(c->x >= left[depth] && c->x + c->w <= right[depth]);
            assert(!c->fully_clipped && c->y >= 0 && c->y + c->h <= sb_view_height(v));
            if (c->text_offset == SIZE_MAX) {
                assert(v->doc.nodes[c->node].tag && !strcmp(v->doc.nodes[c->node].tag, "li"));
            } else {
                assert(c->text_offset + strlen(c->text) <= v->layout.text_length);
                assert(!memcmp(sb_view_text(v) + c->text_offset, c->text, strlen(c->text)));
            }
            if (c->link && strcmp(c->text, " ")) {
                assert(sb_view_link_at(v, c->x, c->y) == c->link);
                assert(sb_view_link_href(v, c->link));
                ++links;
            }
            if (strstr(c->text, "21.32") || strstr(c->text, "21.45")) ++log_lines;
            if (!strcmp(c->text, "Quarry")) assert(c->color == 0x19554b);
        }
    }
    assert(!depth && heading == 1 && links);
    assert(items == (page == 0 ? 5 : 0));
    assert(log_lines == (page == 1 ? 2 : 0));
    assert(stations == (page == 2 ? 2 : 0));
    if (page == 3) {
        int columns = width >= 560 ? 2 : 1;
        assert(cells == 4);
        for (int j = 0; j < cells; ++j) {
            const sb_command *c = entries[j];
            assert(c->color == (j % 2 ? 0xe7f3ef : 0xedf3f9));
            if (j % columns == 0) assert(c->x == edge + 17);
            else {
                const sb_command *left_cell = entries[j - 1];
                assert(c->y == left_cell->y && c->h == left_cell->h);
                assert(c->x == left_cell->x + left_cell->w + 16);
                assert(abs(c->w - left_cell->w) <= 1);
            }
            if (j % columns == columns - 1) assert(c->x + c->w == edge + column - 17);
            if (j >= columns) {
                const sb_command *above = entries[j - columns];
                assert(c->y == above->y + above->h + 12);
            }
        }
    }
}

static void paint(sb_view *v, const char *page, int width, const char *dir) {
    int height = sb_view_height(v);
    assert(height > 0 && height < 4096);
    uint32_t *pixels = malloc((size_t)width * height * sizeof(*pixels));
    struct desk_canvas canvas;
    assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, width, height, width, 1));
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int edge = width > 644 ? (width - 620 + 1) / 2 : 12;
    assert(pixels[12 * width + edge] == 0xcad1db);
    assert(pixels[13 * width + edge + 1] == 0xffffff);
    assert(pixels[12 * width + edge - 1] == 0xedf0f3);
    if (!strcmp(page, "directory.html")) {
        int cells = 0;
        for (size_t i = 0; i < v->layout.count; ++i) {
            const sb_command *c = &v->layout.commands[i];
            if (c->op != SB_FILL || strncmp(v->doc.nodes[c->node].classes, "entry", 5)) continue;
            int last = (c->y + c->h - 1) * width + c->x + c->w - 1;
            assert(last >= 0 && last + width < height * width);
            assert(pixels[last] == (cells % 2 ? 0xe7f3ef : 0xedf3f9));
            assert(pixels[last + 1] == 0xffffff && pixels[last + width] == 0xffffff);
            ++cells;
        }
        assert(cells == 4);
    }
    if (!strcmp(page, "stations.html") && width >= 600) {
        int borders = 0;
        for (size_t i = 0; i < v->layout.count; ++i) {
            const sb_command *c = &v->layout.commands[i];
            if (c->op != SB_PUSH_CLIP || strcmp(v->doc.nodes[c->node].classes, "station")) continue;
            int x = c->x - 12, bottom = c->y + c->h + 11;
            assert(bottom < height && x > 0);
            assert(pixels[bottom * width + x] == 0x348073);
            assert(pixels[bottom * width + x + 20] == 0x348073);
            assert(pixels[bottom * width + x - 1] == 0xffffff);
            ++borders;
        }
        assert(borders == 2);
    }
    if (dir) {
        char path[4096];
        int n = snprintf(path, sizeof(path), "%s/%s-%d.ppm", dir, page, width);
        assert(n > 0 && (size_t)n < sizeof(path));
        FILE *fp = fopen(path, "wb");
        assert(fp);
        fprintf(fp, "P6\n%d %d\n255\n", width, height);
        for (int j = 0; j < width * height; ++j) {
            for (int shift = 16; shift >= 0; shift -= 8) fputc((pixels[j] >> shift) & 255, fp);
        }
        assert(!ferror(fp));
        fclose(fp);
    }
    free(pixels);
}

int main(int argc, char **argv) {
    const char *pages[] = {"index.html", "key.html", "stations.html", "directory.html"};
    const char *phrases[] = {"the observation key to compare", "pine\n\n21.45",
                             "Draw the ridge\nOrchard gate", "ridge.\n03 / REFERENCE"};
    assert(argc == 2 || argc == 3);
    int check_widths = argc == 3 && !strcmp(argv[2], "--sweep");
    const char *dir = argc == 3 && !check_widths ? argv[2] : NULL;
    for (int page = 0; page < 4; ++page) {
        sb_view *v = sb_srvrui_create(NULL);
        sb_site *site = sb_site_create(v);
        assert(v && site);
        open_page(site, argv[1], pages[page]);
        int widths[] = {320, 550, 800, 320};
        int heights[4];
        char original[8192];
        printf("%s", pages[page]);
        for (int i = 0; i < 4; ++i) {
            assert(!sb_view_layout(v, widths[i]));
            check_page(v, widths[i], page);
            if (!i) {
                assert(strlen(sb_view_text(v)) < sizeof(original));
                strcpy(original, sb_view_text(v));
                assert(sb_view_find(v, phrases[page], 0));
            }
            assert(!strcmp(sb_view_text(v), original));
            size_t length;
            const char *selected = sb_view_selection(v, &length);
            assert(selected && length == strlen(phrases[page]));
            assert(!memcmp(selected, phrases[page], length));
            assert(sb_view_selection_y(v) >= 0);
            heights[i] = sb_view_height(v);
            printf(" %dx%d", widths[i], heights[i]);
            if (i < 3) paint(v, pages[page], widths[i], dir);
        }
        puts("");
        if (page == 2 || page == 3) {
            for (int width = page == 2 ? 599 : 559; width <= 645; ++width) {
                assert(!sb_view_layout(v, width));
                check_page(v, width, page);
                assert(!strcmp(sb_view_text(v), original) && sb_view_selection_y(v) >= 0);
            }
        }
        assert(heights[0] == heights[3] && heights[0] > heights[2] && v->parses == 1);
        if (check_widths) sweep_reading_page(v, original, phrases[page]);
        assert(!sb_view_select(v, 0, 0));
        if (dir) benchmark_reading_page(v);
        sb_site_destroy(site);
        sb_view_destroy(v);
    }
    return 0;
}
