#include "reading_sweep.h"
#include <srvr_browser/srvrui.h>
#include <stdlib.h>
#include <string.h>

static size_t paint(sb_view *v, int width, int scale) {
    static const char *const labels[] = {"5.", "4.", "3.", "2.", "1.", "0.",
                                         "1.", "10.", "11.", "15."};
    int height = sb_view_height(v), stride = width * scale;
    uint32_t *pixels = calloc((size_t)stride * height * scale, sizeof *pixels);
    struct desk_canvas canvas;
    struct desk_rect frame = {0, 0, width, height};
    assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(v, &canvas, frame, 0));
    size_t n = 0, link = 0;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op != SB_TEXT) continue;
        if (c->link) {
            link = c->link;
            assert(!strcmp(sb_view_link_href(v, link), "#top"));
            assert(sb_srvrui_link_at(v, frame, 0, c->x + c->w / 2, c->y + 1) == link);
        }
        if (c->text_offset != SIZE_MAX) continue;
        assert(n < sizeof labels / sizeof *labels && !strcmp(c->text, labels[n]));
        assert(c->color == (n == 5 ? 0x91461b : 0x1c3940));
        assert(c->x >= 0 && c->w <= width - c->x && c->y >= 0 && c->h <= height - c->y);
        int ink = 0;
        for (int y = c->y * scale; y < (c->y + c->h) * scale; ++y)
            for (int x = c->x * scale; x < (c->x + c->w) * scale; ++x)
                if (pixels[y * stride + x] == c->color) ++ink;
        assert(ink > 0);
        ++n;
    }
    assert(n == sizeof labels / sizeof *labels && link);
    free(pixels);
    return link;
}

int main(int argc, char **argv) {
    assert(argc == 2 || (argc == 3 && !strcmp(argv[2], "--sweep")));
    FILE *file = fopen(argv[1], "rb");
    char html[8192], original[8192];
    assert(file);
    size_t size = fread(html, 1, sizeof html, file);
    assert(size && feof(file) && !ferror(file));
    fclose(file);
    sb_view *v = sb_srvrui_create(NULL);
    const char *phrase = "first light";
    assert(v && !sb_view_load_html(v, html, size) && !sb_view_layout(v, 800));
    assert(strlen(sb_view_text(v)) < sizeof original);
    strcpy(original, sb_view_text(v));
    size_t link = paint(v, 800, 1);
    assert(!sb_view_focus(v, link) && sb_view_find(v, phrase, 0));
    assert(!sb_view_layout(v, 320) && paint(v, 320, 2) == link);
    size_t length;
    const char *selected = sb_view_selection(v, &length);
    assert(selected && length == strlen(phrase) && !memcmp(selected, phrase, length));
    assert(sb_view_focused(v) == link && !strcmp(sb_view_text(v), original));
    if (argc == 3) sweep_reading_page(v, original, phrase);
    sb_view_destroy(v);
    return 0;
}
