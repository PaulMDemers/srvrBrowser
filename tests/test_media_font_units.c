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

typedef struct { const char *query; unsigned matches; } unit_case;
/* Bits represent Chrome's results at 400, 500 and 600 CSS pixels. */
static const unit_case cases[] = {
    {"(min-width:25em)", 7}, {"(max-width:31.25rem)", 3},
    {"(width:31.25em)", 2}, {"(width >= 31.25rem)", 6},
    {"(25em <= width < 37.5rem)", 3}, {"(37.5rem >= width > 25em)", 6},
    {"(width < 31.251rem)", 3}, {"(width <= 31.249em)", 1},
    {"(width > -1em)", 7}, {"(+0rem < width)", 7},
    {"(width >= 25 em)", 0}, {"(width >= 25emm)", 0},
    {"(width >= 25remx)", 0}, {"(width >= .em)", 0},
    {"(width >= 31.25EM)", 6}, {"(width >= 31.25reM)", 6},
    {"(width >= 0.000001em)", 7}, {"(width < 31.2500000em)", 1},
    {"(width >= 25%)", 0}, {"(width >= 25)", 0},
    {"(25em < width > 37.5rem)", 0}, {"(width > .5em)", 7},
    {"(width < 31.25em) and (width >= 25rem)", 1},
    {"(width >= 31.25rem), (width < 25em)", 6},
    {"(width < 134217727.9375em)", 7}, {"(-134217727.9375rem < width)", 7},
};

static void truth_table(void) {
    const int widths[] = {400, 500, 600};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        for (int overridden = 0; overridden <= 1; ++overridden) {
            char html[1024];
            int n = snprintf(html, sizeof html,
                "<style>%s #panel{width:20px;background:red}@media %s{html{font-size:10px}"
                "#panel{width:40px;background:blue}}</style><div id=panel></div>",
                overridden ? "html{font-size:64px}body{font-size:7px}" : "", cases[i].query);
            assert(n > 0 && (size_t)n < sizeof html);
            sb_view *view = sb_srvrui_create(NULL);
            assert(view && !sb_view_load_html(view, html, (size_t)n));
            size_t panel = node_id(view, "panel");
            for (int j = 0; j < 3; ++j) {
                assert(!sb_view_layout(view, widths[j]));
                int expected = !!(cases[i].matches & (1u << j));
                const sb_style *style = &view->doc.nodes[panel].style;
                if (style->width != (expected ? 40 : 20) ||
                    style->background != (expected ? 0x0000ff : 0xff0000))
                    fprintf(stderr, "%s root override %d width %d: got %d/%06x expected %s\n",
                            cases[i].query, overridden, widths[j], style->width, style->background,
                            expected ? "match" : "no match");
                assert(style->width == (expected ? 40 : 20));
                assert(style->background == (expected ? 0x0000ff : 0xff0000));
                assert(view->doc.nodes[0].style.font_size == (expected ? 10 : overridden ? 64 : 16));
            }
            sb_view_destroy(view);
        }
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
    const char html[] = "<style>html{font-size:64px}body{margin:0}"
        "a{display:block;width:40px;height:20px;background:red}"
        "@media (25em <= width < 37.5rem){html{font-size:10px}a{margin-left:30px;background:blue}}</style>"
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
    assert(!sb_view_layout(view, 749) && view->doc.nodes[link].style.background == 0x0000ff);
    assert(!sb_view_layout(view, 750) && view->doc.nodes[link].style.background == 0xff0000);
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
    puts("media initial font unit checks passed");
}
