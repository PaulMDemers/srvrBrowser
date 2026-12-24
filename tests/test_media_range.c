#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t node_id(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}

typedef struct { const char *query; unsigned matches; } range_case;
/* Bits represent Chrome's results at 400, 500 and 600 CSS pixels. */
static const range_case cases[] = {
    {"(width < 500px)", 1}, {"(width <= 500px)", 3},
    {"(width > 500px)", 4}, {"(width >= 500px)", 6}, {"(width = 500px)", 2},
    {"(500px > width)", 1}, {"(500px >= width)", 3},
    {"(500px < width)", 4}, {"(500px <= width)", 6}, {"(500px = width)", 2},
    {"(400px <= width < 600px)", 3}, {"(600px > width >= 400px)", 3},
    {"(400px < width <= 600px)", 6}, {"(600px >= width > 400px)", 6},
    {"(500px <= width <= 500px)", 2}, {"(500px < width < 400px)", 0},
    {"(400px < width > 600px)", 0}, {"(400px = width = 600px)", 0},
    {"(min-width >= 400px)", 0}, {"(width < = 500px)", 0},
    {"(width < 500px < 600px)", 0}, {"(width < 0)", 0},
    {"(width >= 0)", 7}, {"(width > -5px)", 7},
    {"(min-width: -5px)", 7}, {"(max-width: -5px)", 0},
    {"(min-width: 0)", 7}, {"(width: 500px)", 2},
    {"(width < 5in)", 1}, {"(width < 500.5px)", 3},
    {"(width < 500px), (width >= 600px)", 5},
    {"(width > 400px) and (width <= 600px)", 6},
    {"screen and (width >= 500px)", 6}, {"(width)", 7},
    {"(WIDTH >= 500PX)", 6}, {"(0px < width)", 7},
    {"(-5px < width <= 500px)", 3}, {"(width < -0px)", 0},
    {"(-5px < width < 0)", 0}, {"(width >= +0px)", 7},
    {"(width: 0.0)", 0}, {"(min-width: +0.0)", 7},
    {"(width > 500px), (width < = 500px)", 4},
    {"(width/**/>/**/500px)", 4},
    {"(width < 2147483647px)", 7}, {"(-2147483647px < width)", 7},
    {"(width = 2147483647px)", 0},
};

static void truth_table(void) {
    const int widths[] = {400, 500, 600};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<style>#panel{width:20px;background:red}@media %s{#panel{width:40px;background:blue}}</style>"
            "<div id=panel></div>", cases[i].query);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = sb_srvrui_create(NULL);
        assert(view && !sb_view_load_html(view, html, (size_t)n));
        size_t panel = node_id(view, "panel");
        for (int j = 0; j < 3; ++j) {
            assert(!sb_view_layout(view, widths[j]));
            int expected = !!(cases[i].matches & (1u << j));
            const sb_style *style = &view->doc.nodes[panel].style;
            if (style->width != (expected ? 40 : 20) || style->background != (expected ? 0x0000ff : 0xff0000))
                fprintf(stderr, "%s at %d: got width %d color %06x expected %s\n", cases[i].query,
                        widths[j], style->width, style->background, expected ? "match" : "no match");
            assert(style->width == (expected ? 40 : 20));
            assert(style->background == (expected ? 0x0000ff : 0xff0000));
        }
        sb_view_destroy(view);
    }
}

static const sb_command *link_text(const sb_view *view, size_t link) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *command = &view->layout.commands[i];
        if (command->op == SB_TEXT && command->link == link && command->text && !strcmp(command->text, "Go"))
            return command;
    }
    assert(!"missing link text");
    return NULL;
}

static void frame(sb_view *view, size_t link, int width, int zoom, int on, int density) {
    assert(!sb_view_layout(view, width) && !sb_view_set_zoom(view, zoom));
    int scale = zoom / 100;
    const sb_command *text = link_text(view, link);
    assert(text->x == (on ? 30 : 0) * scale);
    assert(sb_view_target_at(view, text->x + scale, text->y + scale) == link);
    if (on) assert(sb_view_target_at(view, scale, text->y + scale) != link);
    int height = 40 * scale, stride = width * density;
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
    assert(pixels[(size_t)(text->y + 2 * scale) * density * stride +
                  (text->x + 35 * scale) * density] == (on ? 0x0000ff : 0xff0000));
    free(pixels);
}

static void responsive(void) {
    const char html[] = "<style>body{margin:0}a{display:block;width:40px;height:20px;background:red}"
        "@media (400px <= width < 600px){a{margin-left:30px;background:blue}}</style>"
        "<a id=link href='#go'>Go</a>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 399));
    size_t link = node_id(view, "link");
    unsigned parses = view->parses;
    for (int density = 1; density <= 2; ++density) {
        frame(view, link, 399, 100, 0, density);
        frame(view, link, 400, 100, 1, density);
        frame(view, link, 599, 100, 1, density);
        frame(view, link, 600, 100, 0, density);
        frame(view, link, 798, 200, 0, density);
        frame(view, link, 800, 200, 1, density);
        frame(view, link, 1198, 200, 1, density);
        frame(view, link, 1200, 200, 0, density);
    }
    assert(view->parses == parses);
    assert(!sb_view_layout(view, 750) && !sb_view_set_zoom(view, 125));
    assert(view->doc.nodes[link].style.background == 0xff0000);
    assert(!sb_view_layout(view, 749));
    assert(view->doc.nodes[link].style.background == 0x0000ff);
    assert(!sb_view_layout(view, 750));
    assert(view->doc.nodes[link].style.background == 0xff0000);
    const sb_command *old = view->layout.commands;
    size_t limit = view->limits.memory_bytes;
    view->limits.memory_bytes = view->used;
    assert(sb_view_layout(view, 749) == -1 && view->layout.commands == old &&
           view->doc.nodes[link].style.background == 0xff0000);
    view->limits.memory_bytes = limit;
    assert(!sb_view_layout(view, 749) && view->doc.nodes[link].style.background == 0x0000ff);
    sb_view_destroy(view);
}

int main(void) {
    truth_table();
    responsive();
    puts("media width range checks passed");
}
